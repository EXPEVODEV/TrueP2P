#include "TrueP2PMessages.h"

#include "TrueP2PMessageCodec.h"

namespace TrueP2P::Wire
{
	static FTrueP2PStatus Invalid(const TCHAR* What)
	{
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, FTrueP2PPeerId(), What);
	}

	static bool IsValidPeer(FTrueP2PPeerId PeerId) { return PeerId.IsValid(); }

	static void SerializePeer(FTrueP2PWireArchive& Ar, FTrueP2PPeerId& PeerId) { Ar.SerializeInt32(PeerId.Value); }

	static void SerializeName(FTrueP2PWireArchive& Ar, FName& Name)
	{
		FString Text = Name.ToString();
		Ar.SerializeString(Text, MaxNameLength);
		Name = Ar.IsLoading() ? FName(*Text) : Name;
	}

	static bool IsValidName(FName Name)
	{
		return !Name.IsNone() && Name.GetStringLength() <= MaxNameLength;
	}

	static bool IsValidParts(int32 PartIndex, int32 PartCount, int32 MaxParts)
	{
		return PartCount >= 1 && PartCount <= MaxParts && PartIndex >= 0 && PartIndex < PartCount;
	}

	static void SerializeEnum(FTrueP2PWireArchive& Ar, uint8& Byte, uint8 Count)
	{
		Ar.SerializeUInt8(Byte);
		if (Ar.IsLoading() && !Ar.HasFailed() && Byte >= Count)
		{
			Ar.Fail(FString::Printf(TEXT("enum out of range %d"), Byte));
		}
	}
}

using namespace TrueP2P::Wire;

void FTrueP2PHelloMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeInt32(ProtocolVersion);
	uint8 ModeByte = static_cast<uint8>(Mode);
	SerializeEnum(Ar, ModeByte, static_cast<uint8>(ETrueP2PNetMode::ClientToClient) + 1);
	Mode = static_cast<ETrueP2PNetMode>(ModeByte);
	SerializePeer(Ar, PeerId);
	Ar.SerializeString(Address, TrueP2P::MaxAddressLength);
}

FTrueP2PStatus FTrueP2PHelloMessage::Validate() const
{
	// 版とモードの違いは、検査で捨てずに Reject で理由を返すため、ここでは見ない。
	return PeerId.Value >= FTrueP2PPeerId::InvalidValue ? FTrueP2PStatus::Ok() : Invalid(TEXT("Hello peer id"));
}

FTrueP2PStatus FTrueP2PWelcomeMessage::Validate() const
{
	return PeerId.Value >= FTrueP2PPeerId::InvalidValue ? FTrueP2PStatus::Ok() : Invalid(TEXT("Welcome peer id"));
}

void FTrueP2PRejectMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	uint8 Byte = static_cast<uint8>(Reason);
	SerializeEnum(Ar, Byte, static_cast<uint8>(ETrueP2PError::Count));
	Reason = static_cast<ETrueP2PError>(Byte);
}

FTrueP2PStatus FTrueP2PRejectMessage::Validate() const
{
	const bool bKnown = Reason == ETrueP2PError::VersionMismatch || Reason == ETrueP2PError::ModeMismatch || Reason == ETrueP2PError::SessionFull
		|| Reason == ETrueP2PError::Banned || Reason == ETrueP2PError::MeshIncomplete;
	return bKnown ? FTrueP2PStatus::Ok() : Invalid(TEXT("Reject reason"));
}

FTrueP2PStatus FTrueP2PJoinRequestMessage::Validate() const
{
	return Address.IsEmpty() ? Invalid(TEXT("JoinRequest address")) : FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PJoinGrantMessage::Validate() const
{
	return IsValidPeer(PeerId) ? FTrueP2PStatus::Ok() : Invalid(TEXT("JoinGrant peer id"));
}

void FTrueP2PMemberListMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	SerializePeer(Ar, Representative);
	Ar.SerializeInt32(Version);
	Ar.SerializeInt32(NextPeerId);
	Ar.SerializeInt32(PartIndex);
	Ar.SerializeInt32(PartCount);
	Ar.SerializeArray(Members, TrueP2P::MaxMembersPerPart, [](FTrueP2PWireArchive& A, FTrueP2PMember& Member)
	{
		SerializePeer(A, Member.PeerId);
		A.SerializeInt32(Member.Seat);
		A.SerializeBool(Member.bJoined);
		A.SerializeString(Member.Address, TrueP2P::MaxAddressLength);
	});
}

FTrueP2PStatus FTrueP2PMemberListMessage::Validate() const
{
	const int32 MaxParts = FMath::DivideAndRoundUp(TrueP2P::MaxPeers, TrueP2P::MaxMembersPerPart);
	if (!IsValidPeer(Representative) || Version < 1 || !IsValidParts(PartIndex, PartCount, MaxParts))
	{
		return Invalid(TEXT("MemberList header"));
	}
	for (const FTrueP2PMember& Member : Members)
	{
		const bool bOk = IsValidPeer(Member.PeerId) && Member.PeerId.Value < NextPeerId && Member.Seat >= 0 && Member.Seat < TrueP2P::MaxPeers && !Member.Address.IsEmpty();
		if (!bOk)
		{
			return Invalid(TEXT("MemberList member"));
		}
	}
	return FTrueP2PStatus::Ok();
}

bool FTrueP2PMemberListMessage::operator==(const FTrueP2PMemberListMessage& O) const
{
	return Representative == O.Representative && Version == O.Version && NextPeerId == O.NextPeerId && PartIndex == O.PartIndex && PartCount == O.PartCount && Members == O.Members;
}

void FTrueP2PMemberListAckMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	SerializePeer(Ar, Representative);
	Ar.SerializeInt32(Version);
}

FTrueP2PStatus FTrueP2PMemberListAckMessage::Validate() const
{
	return IsValidPeer(Representative) && Version >= 1 ? FTrueP2PStatus::Ok() : Invalid(TEXT("MemberListAck"));
}

void FTrueP2PJoinCompleteMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeInt32(PeerId.Value);
	Ar.SerializeString(Map, TrueP2P::MaxMapLength);
	Ar.SerializeString(Options, TrueP2P::MaxMapLength);
	Ar.SerializeUInt32(Generation);
}

FTrueP2PStatus FTrueP2PJoinCompleteMessage::Validate() const
{
	// 移ったことがあるなら、マップの名前がある。
	return IsValidPeer(PeerId) && (Generation == 0 || !Map.IsEmpty()) ? FTrueP2PStatus::Ok() : Invalid(TEXT("JoinComplete"));
}

void FTrueP2PVisibilityMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeArray(Reports, TrueP2P::MaxPeers, [](FTrueP2PWireArchive& A, FTrueP2PVisibilityReport& Report)
	{
		SerializePeer(A, Report.Reporter);
		A.SerializeUInt32(Report.Sequence);
		A.SerializeArray(Report.Visible, TrueP2P::MaxPeers, [](FTrueP2PWireArchive& B, FTrueP2PPeerId& PeerId) { SerializePeer(B, PeerId); });
	});
}

FTrueP2PStatus FTrueP2PVisibilityMessage::Validate() const
{
	for (const FTrueP2PVisibilityReport& Report : Reports)
	{
		if (!IsValidPeer(Report.Reporter) || Report.Visible.ContainsByPredicate([](FTrueP2PPeerId PeerId) { return !PeerId.IsValid(); }))
		{
			return Invalid(TEXT("Visibility"));
		}
	}
	return FTrueP2PStatus::Ok();
}

void FTrueP2PTravelMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeString(Map, TrueP2P::MaxMapLength);
	Ar.SerializeString(Options, TrueP2P::MaxMapLength);
	Ar.SerializeUInt32(Generation);
}

FTrueP2PStatus FTrueP2PTravelMessage::Validate() const
{
	return Map.IsEmpty() ? Invalid(TEXT("Travel map")) : FTrueP2PStatus::Ok();
}

void FTrueP2PTimeReplyMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeDouble(RequestLocalSeconds);
	Ar.SerializeDouble(SharedSeconds);
}

void FTrueP2PHandoverMapMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	SerializePeer(Ar, PreviousOwner);
	Ar.SerializeArray(Entries, TrueP2P::MaxHandoverEntries, [](FTrueP2PWireArchive& A, FTrueP2PHandoverEntry& Entry)
	{
		A.SerializeUInt64(Entry.PreviousNetGuid);
		A.SerializeUInt64(Entry.NewNetGuid);
	});
}

FTrueP2PStatus FTrueP2PHandoverMapMessage::Validate() const
{
	const bool bZero = Entries.ContainsByPredicate([](const FTrueP2PHandoverEntry& Entry) { return Entry.PreviousNetGuid == 0 || Entry.NewNetGuid == 0; });
	return IsValidPeer(PreviousOwner) && !bZero ? FTrueP2PStatus::Ok() : Invalid(TEXT("HandoverMap"));
}

FTrueP2PStatus FTrueP2PHandoverAckMessage::Validate() const
{
	return IsValidPeer(PreviousOwner) ? FTrueP2PStatus::Ok() : Invalid(TEXT("HandoverAck"));
}

void FTrueP2PIntegrityInquiryMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	SerializePeer(Ar, Inquiry.Initiator);
	Ar.SerializeUInt32(Inquiry.Number);
	SerializePeer(Ar, Inquiry.Suspect);
	SerializeName(Ar, Inquiry.Kind);
}

FTrueP2PStatus FTrueP2PIntegrityInquiryMessage::Validate() const
{
	const bool bOk = IsValidPeer(Inquiry.Initiator) && IsValidPeer(Inquiry.Suspect) && Inquiry.Initiator != Inquiry.Suspect && IsValidName(Inquiry.Kind);
	return bOk ? FTrueP2PStatus::Ok() : Invalid(TEXT("IntegrityInquiry"));
}

bool FTrueP2PIntegrityInquiryMessage::operator==(const FTrueP2PIntegrityInquiryMessage& O) const
{
	return Inquiry.Initiator == O.Inquiry.Initiator && Inquiry.Number == O.Inquiry.Number && Inquiry.Suspect == O.Inquiry.Suspect && Inquiry.Kind == O.Inquiry.Kind;
}

void FTrueP2PIntegrityAnswerMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	SerializePeer(Ar, Answer.Initiator);
	Ar.SerializeUInt32(Answer.Number);
	SerializePeer(Ar, Answer.Suspect);
	SerializeName(Ar, Answer.Kind);
	SerializePeer(Ar, Answer.Answerer);
	Ar.SerializeBool(Answer.bReached);
}

FTrueP2PStatus FTrueP2PIntegrityAnswerMessage::Validate() const
{
	const bool bOk = IsValidPeer(Answer.Initiator) && IsValidPeer(Answer.Suspect) && IsValidPeer(Answer.Answerer) && IsValidName(Answer.Kind);
	return bOk ? FTrueP2PStatus::Ok() : Invalid(TEXT("IntegrityAnswer"));
}

bool FTrueP2PIntegrityAnswerMessage::operator==(const FTrueP2PIntegrityAnswerMessage& O) const
{
	return Answer.Initiator == O.Answer.Initiator && Answer.Number == O.Answer.Number && Answer.Suspect == O.Answer.Suspect && Answer.Kind == O.Answer.Kind
		&& Answer.Answerer == O.Answer.Answerer && Answer.bReached == O.Answer.bReached;
}

void FTrueP2PKickMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	SerializePeer(Ar, Kick.Suspect);
	SerializeName(Ar, Kick.Kind);
	Ar.SerializeBool(Kick.bEndMatch);
}

FTrueP2PStatus FTrueP2PKickMessage::Validate() const
{
	return IsValidPeer(Kick.Suspect) && IsValidName(Kick.Kind) ? FTrueP2PStatus::Ok() : Invalid(TEXT("Kick"));
}

bool FTrueP2PKickMessage::operator==(const FTrueP2PKickMessage& O) const
{
	return Kick.Suspect == O.Kick.Suspect && Kick.Kind == O.Kick.Kind && Kick.bEndMatch == O.Kick.bEndMatch;
}

void FTrueP2PIntegrityValuesMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeInt64(Bucket);
	Ar.SerializeInt32(PartIndex);
	Ar.SerializeInt32(PartCount);
	Ar.SerializeArray(Entries, TrueP2P::MaxIntegrityValuesPerPart, [](FTrueP2PWireArchive& A, FTrueP2PIntegrityValueEntry& Entry)
	{
		SerializeName(A, Entry.Name);
		A.SerializeInt64(Entry.Value);
	});
}

FTrueP2PStatus FTrueP2PIntegrityValuesMessage::Validate() const
{
	const int32 MaxParts = FMath::DivideAndRoundUp(FTrueP2PIntegrityValues::MaxEntriesPerBatch, TrueP2P::MaxIntegrityValuesPerPart);
	const bool bNames = !Entries.ContainsByPredicate([](const FTrueP2PIntegrityValueEntry& Entry) { return !IsValidName(Entry.Name); });
	return IsValidParts(PartIndex, PartCount, MaxParts) && bNames ? FTrueP2PStatus::Ok() : Invalid(TEXT("IntegrityValues"));
}

void FTrueP2PLevelVisibilityMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeString(PackageName, TrueP2P::MaxMapLength);
	Ar.SerializeBool(bVisible);
}

FTrueP2PStatus FTrueP2PLevelVisibilityMessage::Validate() const
{
	return PackageName.IsEmpty() ? Invalid(TEXT("LevelVisibility")) : FTrueP2PStatus::Ok();
}

void FTrueP2PMeasureStartMessage::Serialize(FTrueP2PWireArchive& Ar)
{
	Ar.SerializeUInt32(RunId);
	Ar.SerializeDouble(DurationSeconds);
}

FTrueP2PStatus FTrueP2PMeasureStartMessage::Validate() const
{
	return DurationSeconds > 0.0 ? FTrueP2PStatus::Ok() : Invalid(TEXT("MeasureStart"));
}
