#include "TrueP2PWireArchive.h"

FTrueP2PWireArchive FTrueP2PWireArchive::MakeWriter()
{
	FTrueP2PWireArchive Archive;
	Archive.bLoading = false;
	return Archive;
}

FTrueP2PWireArchive FTrueP2PWireArchive::MakeReader(TConstArrayView<uint8> Bytes)
{
	FTrueP2PWireArchive Archive;
	Archive.bLoading = true;
	Archive.Input = Bytes;
	return Archive;
}

void FTrueP2PWireArchive::Fail(const FString& Reason)
{
	if (!Failure.IsSet())
	{
		Failure = Reason;
	}
}

bool FTrueP2PWireArchive::CanRead(int32 NumBytes)
{
	if (HasFailed())
	{
		return false;
	}
	if (NumBytes < 0 || Position + NumBytes > Input.Num())
	{
		Fail(FString::Printf(TEXT("truncated at %d need %d have %d"), Position, NumBytes, Input.Num()));
		return false;
	}
	return true;
}

void FTrueP2PWireArchive::SerializeRaw(void* Data, int32 NumBytes)
{
	if (!bLoading)
	{
		Output.Append(static_cast<const uint8*>(Data), NumBytes);
		return;
	}
	if (CanRead(NumBytes))
	{
		FMemory::Memcpy(Data, Input.GetData() + Position, NumBytes);
		Position += NumBytes;
	}
}

// 数は、どのプラットフォームでも同じ並びになるよう、リトルエンディアンのプラットフォームだけを対象にそのままコピーする。対象はWindowsだけ。
static_assert(PLATFORM_LITTLE_ENDIAN, "TrueP2P wire format expects a little endian platform.");

void FTrueP2PWireArchive::SerializeUInt8(uint8& Value) { SerializeRaw(&Value, sizeof(Value)); }
void FTrueP2PWireArchive::SerializeUInt16(uint16& Value) { SerializeRaw(&Value, sizeof(Value)); }
void FTrueP2PWireArchive::SerializeUInt32(uint32& Value) { SerializeRaw(&Value, sizeof(Value)); }
void FTrueP2PWireArchive::SerializeUInt64(uint64& Value) { SerializeRaw(&Value, sizeof(Value)); }
void FTrueP2PWireArchive::SerializeInt32(int32& Value) { SerializeRaw(&Value, sizeof(Value)); }
void FTrueP2PWireArchive::SerializeInt64(int64& Value) { SerializeRaw(&Value, sizeof(Value)); }

void FTrueP2PWireArchive::SerializeDouble(double& Value)
{
	SerializeRaw(&Value, sizeof(Value));
	if (bLoading && !HasFailed() && !FMath::IsFinite(Value))
	{
		Fail(TEXT("non finite number"));
	}
}

void FTrueP2PWireArchive::SerializeBool(bool& Value)
{
	uint8 Byte = Value ? 1 : 0;
	SerializeUInt8(Byte);
	if (bLoading && !HasFailed() && Byte > 1)
	{
		Fail(FString::Printf(TEXT("bool out of range %d"), Byte));
	}
	Value = Byte == 1;
}

void FTrueP2PWireArchive::SerializeBytes(TArray<uint8>& Value, int32 MaxLength)
{
	uint16 Length = static_cast<uint16>(FMath::Clamp(Value.Num(), 0, static_cast<int32>(MAX_uint16)));
	if (!bLoading && Value.Num() > MaxLength)
	{
		Fail(FString::Printf(TEXT("bytes too long %d max %d"), Value.Num(), MaxLength));
		return;
	}
	SerializeUInt16(Length);
	if (bLoading && !HasFailed() && Length > MaxLength)
	{
		Fail(FString::Printf(TEXT("bytes too long %d max %d"), Length, MaxLength));
		return;
	}
	if (bLoading)
	{
		if (CanRead(Length))
		{
			Value = TArray<uint8>(Input.GetData() + Position, Length);
			Position += Length;
		}
		return;
	}
	Output.Append(Value);
}

void FTrueP2PWireArchive::SerializeString(FString& Value, int32 MaxLength)
{
	TArray<uint8> Utf8;
	if (!bLoading)
	{
		const FTCHARToUTF8 Converted(*Value);
		Utf8 = TArray<uint8>(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
	}
	SerializeBytes(Utf8, MaxLength);
	if (bLoading && !HasFailed())
	{
		const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Utf8.GetData()), Utf8.Num());
		Value = FString(Converted.Length(), Converted.Get());
	}
}

void FTrueP2PWireArchive::SerializeCount(int32& Count, int32 MaxCount)
{
	if (!bLoading && (Count < 0 || Count > MaxCount))
	{
		Fail(FString::Printf(TEXT("count %d max %d"), Count, MaxCount));
		return;
	}
	uint8 Byte = static_cast<uint8>(FMath::Clamp(Count, 0, static_cast<int32>(MAX_uint8)));
	SerializeUInt8(Byte);
	if (bLoading && !HasFailed() && Byte > MaxCount)
	{
		Fail(FString::Printf(TEXT("count %d max %d"), Byte, MaxCount));
		return;
	}
	Count = Byte;
}
