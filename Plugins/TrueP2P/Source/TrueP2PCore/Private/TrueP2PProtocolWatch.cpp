// 制御の手続きのうち、生存監視、ネットワーク分断、時刻合わせ、マップ移動、違反の照会。
#include "TrueP2PProtocol.h"

#include "TrueP2PQuorum.h"

namespace TrueP2P::ProtocolWatch
{
	/** 見えているピアの報告を送る回数。受信の途絶えを見る時間のうちに4回送る。 */
	constexpr double VisibilityPerTimeout = 4.0;
}

bool FTrueP2PProtocol::IsActiveStage() const
{
	const ETrueP2PSessionState State = GetState();
	return State == ETrueP2PSessionState::Joining || State == ETrueP2PSessionState::Connecting || State == ETrueP2PSessionState::Ready;
}

void FTrueP2PProtocol::Tick(double NowSeconds)
{
	if (GetState() == ETrueP2PSessionState::Idle || GetState() == ETrueP2PSessionState::Traveling)
	{
		return;
	}
	TickJoinTimeouts(NowSeconds);
	if (GetState() == ETrueP2PSessionState::Idle)
	{
		return;
	}
	TickEntranceRetry(NowSeconds);
	ConnectToMissingMembers(NowSeconds);
	CheckMeshComplete(NowSeconds);
	if (IsRepresentative())
	{
		TryGrantPending(NowSeconds);
	}
	if (GetState() != ETrueP2PSessionState::Ready)
	{
		return;
	}
	TickWatch(NowSeconds);
	if (GetState() != ETrueP2PSessionState::Ready)
	{
		return;
	}
	TickTimeSync(NowSeconds);
	TickIntegrity(NowSeconds);
}

void FTrueP2PProtocol::TickJoinTimeouts(double NowSeconds)
{
	const bool bWaiting = GetState() == ETrueP2PSessionState::Joining || GetState() == ETrueP2PSessionState::Connecting;
	const double StartedAt = Membership.IsLocalJoined() ? MeshWaitStartedAtSeconds : JoinStartedAtSeconds;
	if (bWaiting && NowSeconds > StartedAt + Config.JoinTimeoutSeconds)
	{
		EmitError(FTrueP2PError::Make(ETrueP2PError::MeshIncomplete, FTrueP2PPeerId(), FString::Printf(TEXT("after %.0f seconds"), Config.JoinTimeoutSeconds)));
		const bool bJoined = Membership.IsLocalJoined();
		if (!bJoined)
		{
			// 参加をあきらめたことを、つながったピアへ知らせる。代表ピアは一覧から外す。
			RequestLeaveLinks();
		}
		EndSession(bJoined ? ETrueP2PSessionEndReason::ConnectionLost : ETrueP2PSessionEndReason::JoinFailed);
		return;
	}
	if (!IsRepresentative())
	{
		return;
	}
	TArray<FTrueP2PPeerId> Expired;
	for (const FTrueP2PPendingJoin& Pending : PendingJoins)
	{
		if (NowSeconds > Pending.AdmittedAtSeconds + Config.JoinTimeoutSeconds)
		{
			Expired.Add(Pending.PeerId);
		}
	}
	if (Expired.Num() > 0)
	{
		DepartPeers(Expired, ETrueP2PPeerLeftReason::Timeout, NowSeconds);
	}
}

void FTrueP2PProtocol::RequestLeaveLinks()
{
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		if (Pair.Value.PeerId.IsValid() || Pair.Value.bWelcomed)
		{
			SendMessage(Pair.Key, FTrueP2PLeaveMessage());
		}
	}
}

TArray<FTrueP2PPeerId> FTrueP2PProtocol::FindInvisiblePeers(double NowSeconds)
{
	TArray<FTrueP2PPeerId> Invisible;
	for (const FTrueP2PPeerId PeerId : GetJoinedPeers())
	{
		if (PeerId == GetLocalPeerId())
		{
			continue;
		}
		// ひとりで代表ピアのマップへ移っているピアは、上限まで見えているピアとして扱う。
		if (const double* Until = FollowingPeers.Find(PeerId))
		{
			if (NowSeconds < *Until)
			{
				continue;
			}
			FollowingPeers.Remove(PeerId);
		}
		const double LastHeard = LastHeardSeconds.FindOrAdd(PeerId, NowSeconds);
		if (LinkLostPeers.Contains(PeerId) || NowSeconds - LastHeard > Config.PeerTimeoutSeconds)
		{
			Invisible.Add(PeerId);
		}
	}
	return Invisible;
}

void FTrueP2PProtocol::TickWatch(double NowSeconds)
{
	const TArray<FTrueP2PPeerId> Invisible = FindInvisiblePeers(NowSeconds);
	if (Invisible.Num() == 0)
	{
		PartitionSuspectSinceSeconds = -1.0;
	}
	else if (PartitionSuspectSinceSeconds < 0.0)
	{
		// 見えないピアができた。見えている集合をすぐ全ピアへ送り、決まった時間だけ報告を集める。
		PartitionSuspectSinceSeconds = NowSeconds;
		NextVisibilitySeconds = NowSeconds;
	}
	if (NowSeconds >= NextVisibilitySeconds)
	{
		NextVisibilitySeconds = NowSeconds + Config.PeerTimeoutSeconds / TrueP2P::ProtocolWatch::VisibilityPerTimeout;
		SendVisibility(NowSeconds);
	}
	if (PartitionSuspectSinceSeconds >= 0.0 && NowSeconds >= PartitionSuspectSinceSeconds + Config.PartitionGraceSeconds)
	{
		TickPartition(NowSeconds);
	}
}

FTrueP2PVisibilityReport FTrueP2PProtocol::MakeOwnReport(double NowSeconds)
{
	const TArray<FTrueP2PPeerId> Invisible = FindInvisiblePeers(NowSeconds);
	TArray<FTrueP2PPeerId> Visible = GetJoinedPeers().FilterByPredicate([&Invisible](FTrueP2PPeerId PeerId) { return !Invisible.Contains(PeerId); });
	FTrueP2PVisibilityReport* Own = Reports.Find(GetLocalPeerId());
	if (!Own || Own->Visible != Visible)
	{
		VisibilitySequence += 1;
	}
	FTrueP2PVisibilityReport Report{ GetLocalPeerId(), VisibilitySequence, Visible };
	Reports.Add(GetLocalPeerId(), Report);
	return Report;
}

void FTrueP2PProtocol::SendVisibility(double NowSeconds)
{
	// 自分の報告と、知っている他のピアの報告を送る。つながっているピアを伝って、同じまとまりの全ピアが同じ報告を持つ。
	FTrueP2PVisibilityMessage Message;
	Message.Reports.Add(MakeOwnReport(NowSeconds));
	for (const TPair<FTrueP2PPeerId, FTrueP2PVisibilityReport>& Pair : Reports)
	{
		if (Pair.Key != GetLocalPeerId() && GetJoinedPeers().Contains(Pair.Key))
		{
			Message.Reports.Add(Pair.Value);
		}
	}
	SendToJoined(Message);
}

void FTrueP2PProtocol::HandleVisibility(FTrueP2PLink& Link, const FTrueP2PVisibilityMessage& Visibility, double NowSeconds)
{
	for (const FTrueP2PVisibilityReport& Report : Visibility.Reports)
	{
		const FTrueP2PVisibilityReport* Known = Reports.Find(Report.Reporter);
		const bool bNewer = !Known || Report.Sequence > Known->Sequence;
		if (Report.Reporter != GetLocalPeerId() && bNewer && GetJoinedPeers().Contains(Report.Reporter))
		{
			Reports.Add(Report.Reporter, Report);
		}
	}
}

void FTrueP2PProtocol::TickPartition(double NowSeconds)
{
	const TArray<FTrueP2PPeerId> Base = GetJoinedPeers();
	const TArray<FTrueP2PPeerId> Invisible = FindInvisiblePeers(NowSeconds);
	MakeOwnReport(NowSeconds);
	TMap<FTrueP2PPeerId, TArray<FTrueP2PPeerId>> Visible;
	for (const TPair<FTrueP2PPeerId, FTrueP2PVisibilityReport>& Pair : Reports)
	{
		Visible.Add(Pair.Key, Pair.Value.Visible);
	}
	const FTrueP2PQuorumDecision Decision = FTrueP2PQuorum::Decide(Base, Visible, GetLocalPeerId());
	if (!Decision.bContinue && IsWaitingForReports(Invisible, NowSeconds))
	{
		// 自分が外れる判断になったが、まだ決めない。次の周期でもう一度数える。疑いの始まりの時刻は残す。
		return;
	}
	PartitionSuspectSinceSeconds = -1.0;
	FTrueP2PProtocolEvent Event;
	Event.Type = ETrueP2PProtocolEventType::PartitionDecided;
	Event.PeerId = GetLocalPeerId();
	Event.bContinue = Decision.bContinue;
	Event.Continuing = Decision.Continuing;
	Event.Removed = Decision.Removed;
	Emit(Event);
	if (!Decision.bContinue)
	{
		EndSession(ETrueP2PSessionEndReason::Isolated);
		return;
	}
	for (const FTrueP2PPeerId PeerId : Decision.Removed)
	{
		LeftReasons.FindOrAdd(PeerId, Invisible.Contains(PeerId) ? ETrueP2PPeerLeftReason::Timeout : ETrueP2PPeerLeftReason::Isolated);
	}
	if (Decision.Removed.Num() > 0)
	{
		DepartPeers(Decision.Removed, ETrueP2PPeerLeftReason::Timeout, NowSeconds);
	}
}

bool FTrueP2PProtocol::IsWaitingForReports(const TArray<FTrueP2PPeerId>& Invisible, double NowSeconds) const
{
	// 見えないピアの最後の報告が、まだ自分を見えているピアに入れているなら、その報告は自分が見えなくなる前の物。
	// 離脱したピアや落ちたピアの最後の報告はずっとこのまま残る。他のピアがまだ気づいていないと、離脱したピアを含むまとまりが同じ大きさで並び、
	// 参加の古い方を残す決まりで離脱したピアの側が選ばれ、残った自分が外れる。続けて全ピアが外れる。
	// 他のピアは、黙ったピアに受信の途絶えを見る時間で気づき、報告の間隔のうちに知らせが届く。その時間が過ぎるまで待つ。
	// 1組だけが切れた場合は、相手のピアも自分が見えなくなったと報告する。その報告が届いた時点で決める。
	const double WaitSeconds = Config.PeerTimeoutSeconds + Config.PeerTimeoutSeconds / TrueP2P::ProtocolWatch::VisibilityPerTimeout;
	if (NowSeconds >= PartitionSuspectSinceSeconds + Config.PartitionGraceSeconds + WaitSeconds)
	{
		return false;
	}
	for (const FTrueP2PPeerId PeerId : Invisible)
	{
		const FTrueP2PVisibilityReport* Report = Reports.Find(PeerId);
		if (!Report || Report->Visible.Contains(GetLocalPeerId()))
		{
			return true;
		}
	}
	return false;
}

void FTrueP2PProtocol::TickTimeSync(double NowSeconds)
{
	if (IsRepresentative() || NowSeconds < NextTimeRequestSeconds)
	{
		return;
	}
	NextTimeRequestSeconds = NowSeconds + Config.TimeSyncIntervalSeconds;
	SendToMember(GetRepresentative(), FTrueP2PTimeRequestMessage{ NowSeconds });
}

void FTrueP2PProtocol::HandleTimeRequest(FTrueP2PLink& Link, const FTrueP2PTimeRequestMessage& Request, double NowSeconds)
{
	if (IsRepresentative())
	{
		SendMessage(Link.LinkId, FTrueP2PTimeReplyMessage{ Request.RequestLocalSeconds, Clock.GetSharedSeconds(NowSeconds) });
	}
}

void FTrueP2PProtocol::HandleTimeReply(FTrueP2PLink& Link, const FTrueP2PTimeReplyMessage& Reply, double NowSeconds)
{
	if (Link.PeerId != GetRepresentative() || IsRepresentative())
	{
		return;
	}
	const FTrueP2PStatus Status = Clock.AddSample(Reply.RequestLocalSeconds, Reply.SharedSeconds, NowSeconds);
	if (Status.IsError())
	{
		EmitError(FTrueP2PError::Make(Status.GetError().Code, Link.PeerId, Status.GetError().Description));
	}
}

void FTrueP2PProtocol::HandleTravel(FTrueP2PLink& Link, const FTrueP2PTravelMessage& Travel, double NowSeconds)
{
	// 代表ピアからの、今より新しい世代の移動だけを受ける。
	if (Link.PeerId != GetRepresentative())
	{
		return;
	}
	FollowTravel(Link.PeerId, Travel.Map, Travel.Options, Travel.Generation);
}

void FTrueP2PProtocol::FollowTravel(FTrueP2PPeerId From, const FString& Map, const FString& Options, uint32 Generation)
{
	// 今より新しい世代の移動だけに従う。
	if (GetState() != ETrueP2PSessionState::Ready || Generation <= TravelGeneration || Map.IsEmpty())
	{
		return;
	}
	TravelGeneration = Generation;
	TravelMap = Map;
	TravelOptions = Options;
	FTrueP2PProtocolEvent Event;
	Event.Type = ETrueP2PProtocolEventType::TravelRequested;
	Event.PeerId = From;
	Event.Map = Map;
	Event.Options = Options;
	Emit(Event);
	ChangeState(ETrueP2PSessionInput::Travel);
}

void FTrueP2PProtocol::HandleMapOpened(double NowSeconds)
{
	if (GetState() != ETrueP2PSessionState::Traveling)
	{
		return;
	}
	// マップを移ると、エンジンはWorldのNetDriverを全部破棄する。再接続する。
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		ClosedLinkIds.Add(Pair.Key);
	}
	Links.Reset();
	PendingConnects.Reset();
	NextConnectAttemptSeconds.Reset();
	LinkLostPeers.Reset();
	FollowingPeers.Reset();
	MeshWaitStartedAtSeconds = NowSeconds;
	ChangeState(ETrueP2PSessionInput::MapOpened);
	ConnectToMissingMembers(NowSeconds);
	CheckMeshComplete(NowSeconds);
}

void FTrueP2PProtocol::TickIntegrity(double NowSeconds)
{
	ApplyIntegrityOutput(Integrity.Tick(NowSeconds), NowSeconds);
	// 時計が代表ピアに合うまでは、共有の時刻がローカルの起動からの秒数のまま。この値で区切りを決めると、合った後に区切りの番号が大きく飛び、
	// 戻る向きに飛んだピアは、代表ピアの値を古すぎる区切りとして断り続ける。合うまで、値の送信と照合を始めない。
	if (!Clock.IsSynchronized())
	{
		return;
	}
	const TOptional<FTrueP2PIntegrityValueBatch> Batch = Values.Advance(Clock.GetSharedSeconds(NowSeconds));
	if (Batch.IsSet())
	{
		for (const FTrueP2PIntegrityValuesMessage& Part : TrueP2P::SplitIntegrityValues(Batch.GetValue()))
		{
			SendToJoined(Part);
		}
	}
	for (const FTrueP2PIntegrityValueVerdict& Verdict : Values.Compare(GetJoinedPeers()))
	{
		if (Verdict.bViolation)
		{
			ApplyIntegrityOutput(Integrity.ReportViolation(Verdict.PeerId, Verdict.Name, NowSeconds), NowSeconds);
		}
		else
		{
			Integrity.ReportValid(Verdict.PeerId, Verdict.Name);
		}
	}
}

void FTrueP2PProtocol::ApplyIntegrityOutput(const FTrueP2PIntegrityOutput& IntegrityOutput, double NowSeconds)
{
	for (const FTrueP2PIntegrityInquiry& Inquiry : IntegrityOutput.Inquiries)
	{
		// 疑われたピアにも送る。疑われたピアは票を持たず、支持されなかった照会を始めたピアを数えるだけ。
		SendToJoined(FTrueP2PIntegrityInquiryMessage{ Inquiry });
		EmitIntegrityStep(TEXT("inquiry"), Inquiry.Suspect, Inquiry.Initiator, Inquiry.Kind, true);
	}
	for (const FTrueP2PIntegrityAnswer& Answer : IntegrityOutput.Answers)
	{
		SendToJoined(FTrueP2PIntegrityAnswerMessage{ Answer });
		EmitIntegrityStep(TEXT("answer"), Answer.Suspect, Answer.Initiator, Answer.Kind, Answer.bReached);
	}
	for (const FTrueP2PIntegrityRejection& Rejection : IntegrityOutput.Rejections)
	{
		FTrueP2PProtocolEvent Event;
		Event.Type = ETrueP2PProtocolEventType::InquiryRejected;
		Event.PeerId = Rejection.Suspect;
		Event.Kind = Rejection.Kind;
		Emit(Event);
	}
	for (const FTrueP2PError& Error : IntegrityOutput.Errors)
	{
		EmitError(Error);
	}
	for (const FTrueP2PIntegrityKick& Kick : IntegrityOutput.Kicks)
	{
		EmitIntegrityStep(TEXT("decided"), Kick.Suspect, GetLocalPeerId(), Kick.Kind, Kick.bEndMatch);
		SendToMember(Kick.Suspect, FTrueP2PKickMessage{ Kick });
		if (Kick.bEndMatch)
		{
			EndSession(ETrueP2PSessionEndReason::IntegrityFailure);
			return;
		}
		KickPeer(Kick.Suspect, Kick.Kind, NowSeconds);
	}
}

void FTrueP2PProtocol::EmitIntegrityStep(FName Step, FTrueP2PPeerId Suspect, FTrueP2PPeerId Initiator, FName Kind, bool bReached)
{
	FTrueP2PProtocolEvent Event;
	Event.Type = ETrueP2PProtocolEventType::IntegrityStep;
	Event.PeerId = Suspect;
	Event.OtherPeerId = Initiator;
	Event.Kind = Kind;
	Event.Step = Step;
	Event.bReached = bReached;
	Emit(Event);
}

void FTrueP2PProtocol::KickPeer(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds)
{
	// 違反と決まったピアの接続先は、そのセッションの間、参加の申し込みを断る。
	if (const FTrueP2PMember* Member = Membership.GetList().Find(PeerId))
	{
		BannedAddresses.Add(Member->Address);
	}
	if (AnnouncedJoined.Contains(PeerId))
	{
		FTrueP2PProtocolEvent Event;
		Event.Type = ETrueP2PProtocolEventType::PeerKicked;
		Event.PeerId = PeerId;
		Event.Kind = Kind;
		if (const FTrueP2PMember* Member = Membership.GetList().Find(PeerId))
		{
			Event.Map = Member->Address;
		}
		Emit(Event);
	}
	DepartPeers({ PeerId }, ETrueP2PPeerLeftReason::Kicked, NowSeconds);
}

void FTrueP2PProtocol::HandleIntegrityMessage(FTrueP2PLink& Link, const FTrueP2PMessage& Message, double NowSeconds)
{
	const bool bIntegrity = Message.IsType<FTrueP2PIntegrityInquiryMessage>() || Message.IsType<FTrueP2PIntegrityAnswerMessage>()
		|| Message.IsType<FTrueP2PKickMessage>() || Message.IsType<FTrueP2PIntegrityValuesMessage>();
	if (!bIntegrity)
	{
		ForwardExternal(Link, Message);
		return;
	}
	if (GetState() != ETrueP2PSessionState::Ready)
	{
		return;
	}
	if (const FTrueP2PIntegrityInquiryMessage* Inquiry = Message.TryGet<FTrueP2PIntegrityInquiryMessage>())
	{
		ApplyIntegrityOutput(Integrity.ReceiveInquiry(Link.PeerId, Inquiry->Inquiry, NowSeconds), NowSeconds);
		return;
	}
	if (const FTrueP2PIntegrityAnswerMessage* Answer = Message.TryGet<FTrueP2PIntegrityAnswerMessage>())
	{
		ApplyIntegrityOutput(Integrity.ReceiveAnswer(Link.PeerId, Answer->Answer, NowSeconds), NowSeconds);
		return;
	}
	if (const FTrueP2PKickMessage* Kick = Message.TryGet<FTrueP2PKickMessage>())
	{
		HandleKick(Link, *Kick);
		return;
	}
	HandleIntegrityValues(Link, Message.Get<FTrueP2PIntegrityValuesMessage>());
}

void FTrueP2PProtocol::HandleKick(FTrueP2PLink& Link, const FTrueP2PKickMessage& Kick)
{
	const TTrueP2PResult<ETrueP2PIntegrityKickResult> Result = Integrity.ReceiveKick(Link.PeerId, Kick.Kick);
	if (Result.IsError())
	{
		EmitError(Result.GetError());
		return;
	}
	if (Result.GetValue() == ETrueP2PIntegrityKickResult::Kicked)
	{
		EndSession(ETrueP2PSessionEndReason::Kicked);
	}
	else if (Result.GetValue() == ETrueP2PIntegrityKickResult::EndMatch)
	{
		EndSession(ETrueP2PSessionEndReason::IntegrityFailure);
	}
}

void FTrueP2PProtocol::HandleIntegrityValues(FTrueP2PLink& Link, const FTrueP2PIntegrityValuesMessage& Part)
{
	// 時計が合う前は、区切りの番号が相手と比べられない。断らずに捨てる。
	if (!Clock.IsSynchronized())
	{
		return;
	}
	// 部分ごとに、届いた値を足していく。照合は区切りの全ピアの分がそろうか、待つ区切りを過ぎてから行う。
	FTrueP2PIntegrityValueBatch Batch;
	Batch.Bucket = Part.Bucket;
	Batch.Entries = Part.Entries;
	const FTrueP2PStatus Status = Values.ReceiveBatch(Link.PeerId, Batch);
	if (Status.IsError())
	{
		EmitError(Status.GetError());
	}
}

void FTrueP2PProtocol::ForwardExternal(FTrueP2PLink& Link, const FTrueP2PMessage& Message)
{
	// TrueP2PCoreが扱わない種類は、コネクターへ渡す。コネクターが読み直す。
	const TTrueP2PResult<TArray<uint8>> Bytes = Visit([](const auto& Each) { return TrueP2P::EncodeMessage(Each); }, Message);
	if (Bytes.IsError())
	{
		EmitError(Bytes.GetError());
		return;
	}
	FTrueP2PProtocolEvent Event;
	Event.Type = ETrueP2PProtocolEventType::ExternalMessage;
	Event.PeerId = Link.PeerId;
	Event.LinkId = Link.LinkId;
	Event.Bytes = Bytes.GetValue();
	Emit(Event);
}
