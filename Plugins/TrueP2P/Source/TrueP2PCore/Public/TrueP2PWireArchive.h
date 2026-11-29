// 制御のメッセージを、バイト列へ書き、バイト列から読む。
// 読むときは、長さと上限を必ず先に比べる。比べる前に確保しない。壊れたデータでも止まらず、失敗を記録して読むのをやめる。
#pragma once

#include "CoreMinimal.h"

/**
 * 書きと読みを同じ関数で行う。メッセージの Serialize は、書くときも読むときもこの型を受ける。
 * 数はリトルエンディアン。文字列は2バイトの長さとUTF-8のバイト。配列は1バイトの数と要素。
 */
class TRUEP2PCORE_API FTrueP2PWireArchive
{
public:
	/** 書く側を作る。 */
	static FTrueP2PWireArchive MakeWriter();

	/** 読む側を作る。Bytes は読み終えるまで生きていること。 */
	static FTrueP2PWireArchive MakeReader(TConstArrayView<uint8> Bytes);

	bool IsLoading() const { return bLoading; }
	bool HasFailed() const { return Failure.IsSet(); }
	const FString& GetFailure() const { return Failure.GetValue(); }

	/** 読み終えた位置が終わりか。余りのあるデータは壊れているとみなす。 */
	bool IsAtEnd() const { return Position == Input.Num(); }

	const TArray<uint8>& GetBytes() const { return Output; }

	void SerializeUInt8(uint8& Value);
	void SerializeUInt16(uint16& Value);
	void SerializeUInt32(uint32& Value);
	void SerializeUInt64(uint64& Value);
	void SerializeInt32(int32& Value);
	void SerializeInt64(int64& Value);
	void SerializeDouble(double& Value);
	void SerializeBool(bool& Value);

	/** 文字列。MaxLength はUTF-8のバイト数の上限。 */
	void SerializeString(FString& Value, int32 MaxLength);

	/** 生のバイト列。MaxLength は上限。長さは2バイトで持つ。 */
	void SerializeBytes(TArray<uint8>& Value, int32 MaxLength);

	/** 配列の数。読むときは MaxCount を超えたら失敗にする。書くときに超えていれば失敗にする。 */
	void SerializeCount(int32& Count, int32 MaxCount);

	/** 範囲の外の値を読んだ。読み手が値の意味を調べた結果を記録する。 */
	void Fail(const FString& Reason);

	/** 配列を、数と要素の順で読み書きする。 */
	template<typename ElementType, typename FunctionType>
	void SerializeArray(TArray<ElementType>& Values, int32 MaxCount, FunctionType&& SerializeElement)
	{
		int32 Count = Values.Num();
		SerializeCount(Count, MaxCount);
		if (HasFailed())
		{
			return;
		}
		if (bLoading)
		{
			Values.SetNum(Count);
		}
		for (int32 Index = 0; Index < Count && !HasFailed(); ++Index)
		{
			SerializeElement(*this, Values[Index]);
		}
	}

private:
	bool CanRead(int32 NumBytes);
	void SerializeRaw(void* Data, int32 NumBytes);

	bool bLoading = false;
	TArray<uint8> Output;
	TConstArrayView<uint8> Input;
	int32 Position = 0;
	TOptional<FString> Failure;
};
