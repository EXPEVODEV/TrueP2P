#include "TrueP2PIntegrity.h"

const FName FTrueP2PIntegrity::FalseAccusationKind(TEXT("FalseAccusation"));

void FTrueP2PIntegrity::Initialize(FTrueP2PPeerId InLocalPeerId, double NowSeconds, const FTrueP2PIntegrityConfig& InConfig)
{
	Config = InConfig;
	LocalPeerId = InLocalPeerId;
	LocalJoinedAtSeconds = NowSeconds;
	Peers.Reset();
	Counts.Reset();
	Pending.Reset();
	LastInquiryAtSeconds.Reset();
	Kickers.Reset();
	RejectedAgainst.Reset();
	NextInquiryNumber = 1;
}

void FTrueP2PIntegrity::AddPeer(FTrueP2PPeerId PeerId, double JoinedAtSeconds)
{
	if (PeerId != LocalPeerId)
	{
		Peers.Add(PeerId, JoinedAtSeconds);
	}
}

void FTrueP2PIntegrity::RemovePeer(FTrueP2PPeerId PeerId)
{
	Peers.Remove(PeerId);
	Kickers.Remove(PeerId);
	RejectedAgainst.Remove(PeerId);
	for (TPair<FTrueP2PPeerId, TMap<FTrueP2PPeerId, int32>>& Pair : RejectedAgainst)
	{
		Pair.Value.Remove(PeerId);
	}
	for (auto It = Counts.CreateIterator(); It; ++It)
	{
		if (It.Key().Key == PeerId)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		if (It.Value().Inquiry.Suspect == PeerId)
		{
			It.RemoveCurrent();
		}
	}
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::ReportViolation(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds)
{
	if (!Peers.Contains(PeerId) || Kind.IsNone())
	{
		FTrueP2PIntegrityOutput Output;
		Output.Errors.Add(FTrueP2PError::Make(ETrueP2PError::InvalidArgument, PeerId, TEXT("ReportViolation needs another participant and a kind.")));
		return Output;
	}
	return AddCount(PeerId, Kind, NowSeconds);
}

void FTrueP2PIntegrity::ReportValid(FTrueP2PPeerId PeerId, FName Kind)
{
	Counts.Remove(FTrueP2PCountKey(PeerId, Kind));
}

int32 FTrueP2PIntegrity::GetCount(FTrueP2PPeerId PeerId, FName Kind) const
{
	const int32* Count = Counts.Find(FTrueP2PCountKey(PeerId, Kind));
	return Count ? *Count : 0;
}

bool FTrueP2PIntegrity::IsInGrace(FTrueP2PPeerId PeerId, double NowSeconds) const
{
	const double* PeerJoined = Peers.Find(PeerId);
	const double LatestJoin = FMath::Max(LocalJoinedAtSeconds, PeerJoined ? *PeerJoined : LocalJoinedAtSeconds);
	return NowSeconds < LatestJoin + Config.GraceSeconds;
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::AddCount(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds)
{
	if (IsInGrace(PeerId, NowSeconds))
	{
		return FTrueP2PIntegrityOutput();
	}
	int32& Count = Counts.FindOrAdd(FTrueP2PCountKey(PeerId, Kind));
	Count += 1;
	if (Count < Config.Threshold)
	{
		return FTrueP2PIntegrityOutput();
	}
	return StartInquiry(PeerId, Kind, NowSeconds);
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::StartInquiry(FTrueP2PPeerId Suspect, FName Kind, double NowSeconds)
{
	FTrueP2PIntegrityOutput Output;
	if (GetNumParticipants() <= 2)
	{
		// 2ピアでは、どちらが違反したかを決められない。セッションを終える。
		Output.Kicks.Add({ Suspect, Kind, true });
		return Output;
	}
	if (IsRateLimited(LocalPeerId, Suspect, Kind, NowSeconds, Config.InquiryIntervalSeconds))
	{
		return Output;
	}
	LastInquiryAtSeconds.Add(MakeRateKey(LocalPeerId, Suspect, Kind), NowSeconds);
	FTrueP2PIntegrityInquiry Inquiry{ LocalPeerId, NextInquiryNumber++, Suspect, Kind };
	FTrueP2PPendingInquiry& Entry = Pending.Add(FTrueP2PInquiryKey(LocalPeerId, Inquiry.Number));
	Entry.Inquiry = Inquiry;
	Entry.StartedAtSeconds = NowSeconds;
	Entry.NumVoters = GetNumParticipants() - (Peers.Contains(Entry.Inquiry.Suspect) ? 1 : 0);
	Output.Inquiries.Add(Inquiry);
	return Output;
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::ReceiveInquiry(FTrueP2PPeerId From, const FTrueP2PIntegrityInquiry& Inquiry, double NowSeconds)
{
	FTrueP2PIntegrityOutput Output;
	// 疑われたピアにも届く。疑われたピアは票を持たず、結果を見て、支持されなかった照会を始めたピアを数える。
	const bool bValid = From == Inquiry.Initiator && Peers.Contains(From) && Inquiry.Suspect != From && !Inquiry.Kind.IsNone();
	if (!bValid)
	{
		Output.Errors.Add(FTrueP2PError::Make(ETrueP2PError::BadMessage, From, TEXT("IntegrityInquiry")));
		return Output;
	}
	return JoinInquiry(Inquiry, NowSeconds);
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::ReceiveAnswer(FTrueP2PPeerId From, const FTrueP2PIntegrityAnswer& Answer, double NowSeconds)
{
	FTrueP2PIntegrityOutput Output;
	const bool bValid = From == Answer.Answerer && Peers.Contains(From) && Answer.Suspect != From && From != Answer.Initiator;
	if (!bValid)
	{
		Output.Errors.Add(FTrueP2PError::Make(ETrueP2PError::BadMessage, From, TEXT("IntegrityAnswer")));
		return Output;
	}
	// 照会より答えが先に届くことがある。そのときは答えから照会を知り、自分も答える。
	Output = JoinInquiry({ Answer.Initiator, Answer.Number, Answer.Suspect, Answer.Kind }, NowSeconds);
	if (FTrueP2PPendingInquiry* Entry = Pending.Find(FTrueP2PInquiryKey(Answer.Initiator, Answer.Number)))
	{
		Entry->Answers.Add(From, Answer.bReached);
	}
	return Output;
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::JoinInquiry(const FTrueP2PIntegrityInquiry& Inquiry, double NowSeconds)
{
	FTrueP2PIntegrityOutput Output;
	const FTrueP2PInquiryKey Key(Inquiry.Initiator, Inquiry.Number);
	const bool bSelfSuspect = Inquiry.Suspect == LocalPeerId;
	if (Pending.Contains(Key) || !(Peers.Contains(Inquiry.Suspect) || bSelfSuspect) || !Peers.Contains(Inquiry.Initiator))
	{
		return Output;
	}
	// 同じピアが同じ相手のピアと種類で照会を繰り返すのは、間隔を空けたものだけを受ける。
	if (IsRateLimited(Inquiry.Initiator, Inquiry.Suspect, Inquiry.Kind, NowSeconds, Config.InquiryIntervalSeconds * ReceiverIntervalShare))
	{
		return Output;
	}
	LastInquiryAtSeconds.Add(MakeRateKey(Inquiry.Initiator, Inquiry.Suspect, Inquiry.Kind), NowSeconds);
	FTrueP2PPendingInquiry& Entry = Pending.Add(Key);
	Entry.Inquiry = Inquiry;
	Entry.StartedAtSeconds = NowSeconds;
	Entry.NumVoters = GetNumParticipants() - (Peers.Contains(Entry.Inquiry.Suspect) || bSelfSuspect ? 1 : 0);
	if (bSelfSuspect)
	{
		// 自分が疑われた照会。答えずに、他のピアの答えから同じ結論を数える。
		return Output;
	}
	const bool bReached = !IsInGrace(Inquiry.Suspect, NowSeconds) && GetCount(Inquiry.Suspect, Inquiry.Kind) >= Config.Threshold;
	Entry.Answers.Add(LocalPeerId, bReached);
	Output.Answers.Add({ Inquiry.Initiator, Inquiry.Number, Inquiry.Suspect, Inquiry.Kind, LocalPeerId, bReached });
	return Output;
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::Tick(double NowSeconds)
{
	FTrueP2PIntegrityOutput Output;
	TArray<FTrueP2PPendingInquiry> Due;
	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		if (NowSeconds >= It.Value().StartedAtSeconds + Config.AnswerSeconds)
		{
			Due.Add(It.Value());
			It.RemoveCurrent();
		}
	}
	for (const FTrueP2PPendingInquiry& Entry : Due)
	{
		Output.Append(DecideInquiry(Entry, NowSeconds));
	}
	return Output;
}

int32 FTrueP2PIntegrity::CountYes(const FTrueP2PPendingInquiry& Entry) const
{
	// 始めたピアは賛成に数える。
	int32 Yes = 1;
	for (const TPair<FTrueP2PPeerId, bool>& Answer : Entry.Answers)
	{
		const bool bVoter = Answer.Key != Entry.Inquiry.Initiator && Answer.Key != Entry.Inquiry.Suspect && (Answer.Key == LocalPeerId || Peers.Contains(Answer.Key));
		Yes += bVoter && Answer.Value ? 1 : 0;
	}
	return Yes;
}

TArray<FTrueP2PIntegrityKick> FTrueP2PIntegrity::DecideKicksAbout(FTrueP2PPeerId Suspect)
{
	TArray<FTrueP2PIntegrityKick> Kicks;
	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		const FTrueP2PPendingInquiry& Entry = It.Value();
		if (Entry.Inquiry.Suspect != Suspect)
		{
			continue;
		}
		if (CountYes(Entry) * 2 > Entry.NumVoters)
		{
			Kicks.Add({ Suspect, Entry.Inquiry.Kind, false });
			Counts.Remove(FTrueP2PCountKey(Entry.Inquiry.Initiator, FalseAccusationKind));
		}
		It.RemoveCurrent();
	}
	if (Kicks.Num() > 0)
	{
		UndoRejectionsAbout(Suspect);
	}
	return Kicks;
}

FTrueP2PIntegrityOutput FTrueP2PIntegrity::DecideInquiry(const FTrueP2PPendingInquiry& Entry, double NowSeconds)
{
	const FTrueP2PIntegrityInquiry& Inquiry = Entry.Inquiry;
	// 票は、照会を知った時点の、疑われたピアを除くピア。
	// 途中でピアが離脱しても票の数を減らさない。減らすと、残った少数だけで違反と決まってしまう。
	const int32 Voters = Entry.NumVoters;
	const int32 Yes = CountYes(Entry);
	FTrueP2PIntegrityOutput Output;
	if (Yes * 2 > Voters)
	{
		// 疑われたピアは、自分を外す知らせを他のピアから受ける。
		if (Inquiry.Suspect != LocalPeerId)
		{
			Output.Kicks.Add({ Inquiry.Suspect, Inquiry.Kind, false });
		}
		Counts.Remove(FTrueP2PCountKey(Inquiry.Initiator, FalseAccusationKind));
		UndoRejectionsAbout(Inquiry.Suspect);
		return Output;
	}
	if (Inquiry.Initiator == LocalPeerId)
	{
		Output.Rejections.Add({ Inquiry.Suspect, Inquiry.Kind });
		return Output;
	}
	if (!Peers.Contains(Inquiry.Initiator))
	{
		return Output;
	}
	const int32 Before = GetCount(Inquiry.Initiator, FalseAccusationKind);
	Output = AddCount(Inquiry.Initiator, FalseAccusationKind, NowSeconds);
	if (GetCount(Inquiry.Initiator, FalseAccusationKind) > Before)
	{
		RejectedAgainst.FindOrAdd(Inquiry.Suspect).FindOrAdd(Inquiry.Initiator) += 1;
	}
	return Output;
}

void FTrueP2PIntegrity::UndoRejectionsAbout(FTrueP2PPeerId Suspect)
{
	// 違反と決まったピアを訴えて支持されなかった照会は、偽の申告ではなかった。その分の FalseAccusation を戻す。
	// ピアによって見える照会が違うため、先に数えたピアの照会が、後から数えたピアに支持されないことがある。
	TMap<FTrueP2PPeerId, int32> Rejected;
	RejectedAgainst.RemoveAndCopyValue(Suspect, Rejected);
	for (const TPair<FTrueP2PPeerId, int32>& Pair : Rejected)
	{
		if (int32* Count = Counts.Find(FTrueP2PCountKey(Pair.Key, FalseAccusationKind)))
		{
			*Count = FMath::Max(0, *Count - Pair.Value);
		}
	}
}

TTrueP2PResult<ETrueP2PIntegrityKickResult> FTrueP2PIntegrity::ReceiveKick(FTrueP2PPeerId From, const FTrueP2PIntegrityKick& Kick)
{
	if (Kick.Suspect != LocalPeerId || !Peers.Contains(From))
	{
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, From, TEXT("Kick"));
	}
	if (Kick.bEndMatch)
	{
		// セッションを終える知らせは、2ピアのときだけ受ける。3ピア以上で1ピアが送っても従わない。
		return TTrueP2PResult<ETrueP2PIntegrityKickResult>::Ok(GetNumParticipants() <= 2 ? ETrueP2PIntegrityKickResult::EndMatch : ETrueP2PIntegrityKickResult::Pending);
	}
	Kickers.Add(From);
	const bool bMajority = Kickers.Num() * 2 > Peers.Num();
	return TTrueP2PResult<ETrueP2PIntegrityKickResult>::Ok(bMajority ? ETrueP2PIntegrityKickResult::Kicked : ETrueP2PIntegrityKickResult::Pending);
}

bool FTrueP2PIntegrity::IsRateLimited(FTrueP2PPeerId Initiator, FTrueP2PPeerId Suspect, FName Kind, double NowSeconds, double IntervalSeconds) const
{
	const double* Last = LastInquiryAtSeconds.Find(MakeRateKey(Initiator, Suspect, Kind));
	return Last && NowSeconds < *Last + IntervalSeconds;
}

FString FTrueP2PIntegrity::MakeRateKey(FTrueP2PPeerId Initiator, FTrueP2PPeerId Suspect, FName Kind) const
{
	return FString::Printf(TEXT("%d/%d/%s"), Initiator.Value, Suspect.Value, *Kind.ToString());
}
