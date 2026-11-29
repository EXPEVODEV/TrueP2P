#include "TrueP2PMessageCodec.h"

namespace TrueP2P::Codec
{
	using FTrueP2PDecodeFunction = TTrueP2PResult<FTrueP2PMessage> (*)(FTrueP2PWireArchive& Ar, FTrueP2PPeerId From);

	template<typename MessageType>
	static TTrueP2PResult<FTrueP2PMessage> DecodeAs(FTrueP2PWireArchive& Ar, FTrueP2PPeerId From)
	{
		MessageType Message;
		Message.Serialize(Ar);
		if (Ar.HasFailed() || !Ar.IsAtEnd())
		{
			const FString Reason = Ar.HasFailed() ? Ar.GetFailure() : FString(TEXT("trailing bytes"));
			return FTrueP2PError::Make(ETrueP2PError::BadMessage, From, FString::Printf(TEXT("%s %s"), GetMessageTypeName(MessageType::Type), *Reason));
		}
		const FTrueP2PStatus Valid = Message.Validate();
		if (Valid.IsError())
		{
			return FTrueP2PError::Make(ETrueP2PError::BadMessage, From, Valid.GetError().Description);
		}
		return TTrueP2PResult<FTrueP2PMessage>::Ok(FTrueP2PMessage(TInPlaceType<MessageType>(), MoveTemp(Message)));
	}

	struct FTrueP2PMessageEntry
	{
		const TCHAR* Name;
		FTrueP2PDecodeFunction Decode;
	};

	// ETrueP2PMessageType と同じ並び。先頭は種類0の空き。
	static const FTrueP2PMessageEntry Entries[] = {
		{ TEXT("None"), nullptr },
		{ TEXT("Hello"), &DecodeAs<FTrueP2PHelloMessage> },
		{ TEXT("Welcome"), &DecodeAs<FTrueP2PWelcomeMessage> },
		{ TEXT("Reject"), &DecodeAs<FTrueP2PRejectMessage> },
		{ TEXT("JoinRequest"), &DecodeAs<FTrueP2PJoinRequestMessage> },
		{ TEXT("JoinGrant"), &DecodeAs<FTrueP2PJoinGrantMessage> },
		{ TEXT("MemberList"), &DecodeAs<FTrueP2PMemberListMessage> },
		{ TEXT("MemberListAck"), &DecodeAs<FTrueP2PMemberListAckMessage> },
		{ TEXT("JoinReady"), &DecodeAs<FTrueP2PJoinReadyMessage> },
		{ TEXT("JoinComplete"), &DecodeAs<FTrueP2PJoinCompleteMessage> },
		{ TEXT("Leave"), &DecodeAs<FTrueP2PLeaveMessage> },
		{ TEXT("Visibility"), &DecodeAs<FTrueP2PVisibilityMessage> },
		{ TEXT("Travel"), &DecodeAs<FTrueP2PTravelMessage> },
		{ TEXT("TimeRequest"), &DecodeAs<FTrueP2PTimeRequestMessage> },
		{ TEXT("TimeReply"), &DecodeAs<FTrueP2PTimeReplyMessage> },
		{ TEXT("HandoverMap"), &DecodeAs<FTrueP2PHandoverMapMessage> },
		{ TEXT("HandoverAck"), &DecodeAs<FTrueP2PHandoverAckMessage> },
		{ TEXT("IntegrityInquiry"), &DecodeAs<FTrueP2PIntegrityInquiryMessage> },
		{ TEXT("IntegrityAnswer"), &DecodeAs<FTrueP2PIntegrityAnswerMessage> },
		{ TEXT("Kick"), &DecodeAs<FTrueP2PKickMessage> },
		{ TEXT("IntegrityValues"), &DecodeAs<FTrueP2PIntegrityValuesMessage> },
		{ TEXT("LevelVisibility"), &DecodeAs<FTrueP2PLevelVisibilityMessage> },
		{ TEXT("MeasureStart"), &DecodeAs<FTrueP2PMeasureStartMessage> },
		{ TEXT("MeasureStop"), &DecodeAs<FTrueP2PMeasureStopMessage> },
	};
	static_assert(UE_ARRAY_COUNT(Entries) == static_cast<SIZE_T>(ETrueP2PMessageType::Count), "Every message type needs a decoder.");
}

namespace TrueP2P
{
	const TCHAR* GetMessageTypeName(ETrueP2PMessageType Type)
	{
		const int32 Index = static_cast<int32>(Type);
		return Index > 0 && Index < static_cast<int32>(ETrueP2PMessageType::Count) ? Codec::Entries[Index].Name : TEXT("Unknown");
	}

	TTrueP2PResult<FTrueP2PMessage> DecodeMessage(TConstArrayView<uint8> Bytes, FTrueP2PPeerId From)
	{
		if (Bytes.Num() == 0 || Bytes.Num() > MaxMessageBytes)
		{
			return FTrueP2PError::Make(ETrueP2PError::BadMessage, From, FString::Printf(TEXT("size %d"), Bytes.Num()));
		}
		const int32 Index = Bytes[0];
		if (Index <= 0 || Index >= static_cast<int32>(ETrueP2PMessageType::Count))
		{
			return FTrueP2PError::Make(ETrueP2PError::BadMessage, From, FString::Printf(TEXT("type %d"), Index));
		}
		FTrueP2PWireArchive Ar = FTrueP2PWireArchive::MakeReader(Bytes.RightChop(1));
		return Codec::Entries[Index].Decode(Ar, From);
	}

	TArray<FTrueP2PMemberListMessage> SplitMemberList(const FTrueP2PMemberList& List)
	{
		const int32 PartCount = FMath::Max(1, FMath::DivideAndRoundUp(List.Members.Num(), MaxMembersPerPart));
		TArray<FTrueP2PMemberListMessage> Parts;
		for (int32 PartIndex = 0; PartIndex < PartCount; ++PartIndex)
		{
			FTrueP2PMemberListMessage& Part = Parts.AddDefaulted_GetRef();
			Part.Representative = List.Representative;
			Part.Version = List.Version;
			Part.NextPeerId = List.NextPeerId;
			Part.PartIndex = PartIndex;
			Part.PartCount = PartCount;
			const int32 First = PartIndex * MaxMembersPerPart;
			const int32 Count = FMath::Min(MaxMembersPerPart, List.Members.Num() - First);
			Part.Members.Append(List.Members.GetData() + First, FMath::Max(0, Count));
		}
		return Parts;
	}

	TArray<FTrueP2PIntegrityValuesMessage> SplitIntegrityValues(const FTrueP2PIntegrityValueBatch& Batch)
	{
		const int32 PartCount = FMath::Max(1, FMath::DivideAndRoundUp(Batch.Entries.Num(), MaxIntegrityValuesPerPart));
		TArray<FTrueP2PIntegrityValuesMessage> Parts;
		for (int32 PartIndex = 0; PartIndex < PartCount; ++PartIndex)
		{
			FTrueP2PIntegrityValuesMessage& Part = Parts.AddDefaulted_GetRef();
			Part.Bucket = Batch.Bucket;
			Part.PartIndex = PartIndex;
			Part.PartCount = PartCount;
			const int32 First = PartIndex * MaxIntegrityValuesPerPart;
			const int32 Count = FMath::Min(MaxIntegrityValuesPerPart, Batch.Entries.Num() - First);
			Part.Entries.Append(Batch.Entries.GetData() + First, FMath::Max(0, Count));
		}
		return Parts;
	}
}
