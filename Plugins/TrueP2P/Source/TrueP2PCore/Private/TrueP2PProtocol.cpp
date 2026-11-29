// 制御の手続きのうち、API、出力、接続、送信。参加の手続きは TrueP2PProtocolJoin.cpp、生存監視は TrueP2PProtocolWatch.cpp。
#include "TrueP2PProtocol.h"

namespace TrueP2P::ProtocolDetail
{
	static FTrueP2PProtocolEvent MakeEvent(ETrueP2PProtocolEventType Type, FTrueP2PPeerId PeerId = FTrueP2PPeerId())
	{
		FTrueP2PProtocolEvent Event;
		Event.Type = Type;
		Event.PeerId = PeerId;
		return Event;
	}
}

using namespace TrueP2P::ProtocolDetail;

FTrueP2PStatus FTrueP2PProtocol::RequestStart(const FTrueP2PProtocolConfig& InConfig, double NowSeconds)
{
	if (InConfig.Mode == ETrueP2PNetMode::Off)
	{
		return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, FTrueP2PPeerId(), TEXT("Mode Off cannot start a session."));
	}
	const FTrueP2PStatus Status = Stage.Apply(ETrueP2PSessionInput::Start);
	if (Status.IsOk())
	{
		Config = InConfig;
		JoinStartedAtSeconds = NowSeconds;
		ChangeState(ETrueP2PSessionInput::Count);
	}
	return Status;
}

FTrueP2PStatus FTrueP2PProtocol::RequestJoin(const FTrueP2PProtocolConfig& InConfig, const FString& InEntranceAddress, double NowSeconds)
{
	if (InConfig.Mode == ETrueP2PNetMode::Off || InEntranceAddress.IsEmpty() || InEntranceAddress.Len() > TrueP2P::MaxAddressLength)
	{
		return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, FTrueP2PPeerId(), TEXT("JoinSession needs a mode and an address of 1 to 256 characters."));
	}
	const FTrueP2PStatus Status = Stage.Apply(ETrueP2PSessionInput::Join);
	if (Status.IsOk())
	{
		Config = InConfig;
		EntranceAddress = InEntranceAddress;
		JoinStartedAtSeconds = NowSeconds;
		EntranceRetryAtSeconds = -1.0;
		EntranceRetryUntilSeconds = NowSeconds + TrueP2P::EntranceRetrySeconds;
		ChangeState(ETrueP2PSessionInput::Count);
	}
	return Status;
}

FTrueP2PStatus FTrueP2PProtocol::RequestLeave(double NowSeconds)
{
	if (GetState() == ETrueP2PSessionState::Idle)
	{
		return FTrueP2PError::Make(ETrueP2PError::WrongState, FTrueP2PPeerId(), TEXT("state=Idle"));
	}
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		if (Pair.Value.PeerId.IsValid())
		{
			SendMessage(Pair.Key, FTrueP2PLeaveMessage());
		}
	}
	EndSession(ETrueP2PSessionEndReason::Left);
	return FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PProtocol::RequestTravel(const FString& Map, const FString& Options, double NowSeconds)
{
	const FTrueP2PStatus Ready = Stage.RequireReady();
	if (Ready.IsError())
	{
		return Ready;
	}
	if (!IsRepresentative())
	{
		return FTrueP2PError::Make(ETrueP2PError::NotRepresentative, GetLocalPeerId());
	}
	if (Map.IsEmpty() || Map.Len() > TrueP2P::MaxMapLength || Options.Len() > TrueP2P::MaxMapLength)
	{
		return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, GetLocalPeerId(), TEXT("TravelToMap needs a map of 1 to 256 characters."));
	}
	TravelGeneration += 1;
	TravelMap = Map;
	TravelOptions = Options;
	SendToJoined(FTrueP2PTravelMessage{ Map, Options, TravelGeneration });
	FTrueP2PProtocolEvent Event = MakeEvent(ETrueP2PProtocolEventType::TravelRequested, GetLocalPeerId());
	Event.Map = Map;
	Event.Options = Options;
	Emit(Event);
	ChangeState(ETrueP2PSessionInput::Travel);
	return FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PProtocol::ReportViolation(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds)
{
	const FTrueP2PStatus Ready = Stage.RequireReady();
	if (Ready.IsError())
	{
		return Ready;
	}
	if (Kind.IsNone() || Kind.GetStringLength() > TrueP2P::MaxNameLength || !GetJoinedPeers().Contains(PeerId) || PeerId == GetLocalPeerId())
	{
		return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, PeerId, TEXT("ReportViolation needs another participant and a kind of 1 to 64 characters."));
	}
	ApplyIntegrityOutput(Integrity.ReportViolation(PeerId, Kind, NowSeconds), NowSeconds);
	return FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PProtocol::ReportValid(FTrueP2PPeerId PeerId, FName Kind)
{
	const FTrueP2PStatus Ready = Stage.RequireReady();
	if (Ready.IsError())
	{
		return Ready;
	}
	if (Kind.IsNone() || Kind.GetStringLength() > TrueP2P::MaxNameLength || !GetJoinedPeers().Contains(PeerId))
	{
		return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, PeerId, TEXT("ReportValid needs a participant and a kind of 1 to 64 characters."));
	}
	Integrity.ReportValid(PeerId, Kind);
	return FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PProtocol::SubmitIntegrityValue(FName Name, int64 Value)
{
	const FTrueP2PStatus Ready = Stage.RequireReady();
	return Ready.IsError() ? Ready : Values.Submit(Name, Value);
}

FTrueP2PStatus FTrueP2PProtocol::SendToPeer(FTrueP2PPeerId PeerId, const TArray<uint8>& Bytes)
{
	const int32 LinkId = FindLinkTo(PeerId);
	if (LinkId == INDEX_NONE)
	{
		return FTrueP2PError::Make(ETrueP2PError::PeerTimeout, PeerId, TEXT("No link to the peer."));
	}
	SendBytes(LinkId, Bytes);
	return FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PProtocol::SendToAll(const TArray<uint8>& Bytes)
{
	for (const FTrueP2PPeerId PeerId : GetJoinedPeers())
	{
		const int32 LinkId = PeerId == GetLocalPeerId() ? INDEX_NONE : FindLinkTo(PeerId);
		if (LinkId != INDEX_NONE)
		{
			SendBytes(LinkId, Bytes);
		}
	}
	return FTrueP2PStatus::Ok();
}

FTrueP2PProtocolOutput FTrueP2PProtocol::ConsumeOutput()
{
	FTrueP2PProtocolOutput Out = MoveTemp(Output);
	Output = FTrueP2PProtocolOutput();
	return Out;
}

FTrueP2PPeerId FTrueP2PProtocol::GetLocalPeerId() const
{
	return bMembershipReady ? Membership.GetLocalPeerId() : FTrueP2PPeerId();
}

FTrueP2PPeerId FTrueP2PProtocol::GetRepresentative() const
{
	return bMembershipReady ? Membership.GetRepresentative() : FTrueP2PPeerId();
}

bool FTrueP2PProtocol::IsRepresentative() const
{
	return bMembershipReady && Membership.IsRepresentative();
}

TArray<FTrueP2PPeerId> FTrueP2PProtocol::GetJoinedPeers() const
{
	TArray<FTrueP2PPeerId> Joined;
	if (!bMembershipReady)
	{
		return Joined;
	}
	for (const FTrueP2PMember& Member : Membership.GetList().Members)
	{
		const bool bSelf = Member.PeerId == Membership.GetLocalPeerId();
		if ((Member.bJoined || (bSelf && Membership.IsLocalJoined())) && !Membership.IsDeparted(Member.PeerId))
		{
			Joined.Add(Member.PeerId);
		}
	}
	return Joined;
}

FTrueP2PPeerId FTrueP2PProtocol::GetPeerOfLink(int32 LinkId) const
{
	const FTrueP2PLink* Link = Links.Find(LinkId);
	return Link ? Link->PeerId : FTrueP2PPeerId();
}

int32 FTrueP2PProtocol::GetOutgoingLinkOf(FTrueP2PPeerId PeerId) const
{
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		if (Pair.Value.bOutgoing && Pair.Value.bWelcomed && Pair.Value.PeerId == PeerId)
		{
			return Pair.Key;
		}
	}
	return INDEX_NONE;
}

void FTrueP2PProtocol::ChangeState(ETrueP2PSessionInput Input)
{
	if (Input != ETrueP2PSessionInput::Count)
	{
		// 状態遷移図に無い遷移は手続きの誤り。遷移はテストで確かめてある。
		const FTrueP2PStatus Status = Stage.Apply(Input);
		checkf(Status.IsOk(), TEXT("%s"), *Status.GetError().Description);
	}
	for (const FTrueP2PStateChange& Change : Stage.ConsumeChanges())
	{
		FTrueP2PProtocolEvent Event = MakeEvent(ETrueP2PProtocolEventType::StateChanged, GetLocalPeerId());
		Event.FromState = Change.From;
		Event.ToState = Change.To;
		Emit(Event);
	}
}

void FTrueP2PProtocol::EmitError(const FTrueP2PError& Error)
{
	FTrueP2PProtocolEvent Event = MakeEvent(ETrueP2PProtocolEventType::Error, Error.PeerId);
	Event.Error = Error;
	Emit(Event);
}

void FTrueP2PProtocol::EndSession(ETrueP2PSessionEndReason Reason)
{
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		FTrueP2PProtocolAction Close;
		Close.Type = ETrueP2PProtocolActionType::Close;
		Close.LinkId = Pair.Key;
		Output.Actions.Add(Close);
		ClosedLinkIds.Add(Pair.Key);
	}
	FTrueP2PProtocolEvent Event = MakeEvent(ETrueP2PProtocolEventType::SessionEnded, GetLocalPeerId());
	Event.EndReason = Reason;
	Emit(Event);
	ChangeState(Reason == ETrueP2PSessionEndReason::Left ? ETrueP2PSessionInput::Leave : ETrueP2PSessionInput::Ended);
	ResetSession();
}

void FTrueP2PProtocol::ResetSession()
{
	Membership = FTrueP2PMembership();
	Clock = FTrueP2PClockSync();
	Integrity = FTrueP2PIntegrity();
	Values = FTrueP2PIntegrityValues();
	Assembler.Reset();
	LocalAddress.Reset();
	EntranceAddress.Reset();
	bMembershipReady = false;
	bJoinReadySent = false;
	GrantedPeerId = FTrueP2PPeerId();
	PendingInitialList.Reset();
	Links.Reset();
	PendingConnects.Reset();
	NextConnectAttemptSeconds.Reset();
	Acked.Reset();
	PendingJoins.Reset();
	AnnouncedJoined.Reset();
	LeftReasons.Reset();
	BannedAddresses.Reset();
	LastHeardSeconds.Reset();
	LinkLostPeers.Reset();
	FollowingPeers.Reset();
	Reports.Reset();
	PartitionSuspectSinceSeconds = -1.0;
	TravelGeneration = 0;
	TravelMap.Reset();
	TravelOptions.Reset();
	LastRepresentative = FTrueP2PPeerId();
}

void FTrueP2PProtocol::DropLink(int32 LinkId)
{
	FTrueP2PProtocolAction Close;
	Close.Type = ETrueP2PProtocolActionType::Close;
	Close.LinkId = LinkId;
	Output.Actions.Add(Close);
	ClosedLinkIds.Add(LinkId);
	Links.Remove(LinkId);
}

int32 FTrueP2PProtocol::RequestConnect(const FString& Address)
{
	const int32 ConnectId = NextConnectId++;
	PendingConnects.Add(ConnectId, Address);
	FTrueP2PProtocolAction Action;
	Action.Type = ETrueP2PProtocolActionType::Connect;
	Action.ConnectId = ConnectId;
	Action.Address = Address;
	Output.Actions.Add(Action);
	return ConnectId;
}

void FTrueP2PProtocol::SendBytes(int32 LinkId, TArray<uint8> Bytes)
{
	FTrueP2PProtocolAction Action;
	Action.Type = ETrueP2PProtocolActionType::Send;
	Action.LinkId = LinkId;
	Action.Bytes = MoveTemp(Bytes);
	Output.Actions.Add(MoveTemp(Action));
}

int32 FTrueP2PProtocol::FindLinkTo(FTrueP2PPeerId PeerId) const
{
	// 自分がつないだ接続を先に使う。無ければ相手のピアがつないできた接続。
	int32 Incoming = INDEX_NONE;
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		if (Pair.Value.PeerId != PeerId || !PeerId.IsValid())
		{
			continue;
		}
		if (Pair.Value.bOutgoing && Pair.Value.bWelcomed)
		{
			return Pair.Key;
		}
		Incoming = Pair.Value.bOutgoing ? Incoming : Pair.Key;
	}
	return Incoming;
}

void FTrueP2PProtocol::CloseLinksOf(FTrueP2PPeerId PeerId)
{
	for (auto It = Links.CreateIterator(); It; ++It)
	{
		if (It.Value().PeerId == PeerId)
		{
			FTrueP2PProtocolAction Close;
			Close.Type = ETrueP2PProtocolActionType::Close;
			Close.LinkId = It.Key();
			Output.Actions.Add(Close);
			ClosedLinkIds.Add(It.Key());
			It.RemoveCurrent();
		}
	}
}

void FTrueP2PProtocol::SendMemberList(int32 LinkId)
{
	for (const FTrueP2PMemberListMessage& Part : TrueP2P::SplitMemberList(Membership.GetList()))
	{
		SendMessage(LinkId, Part);
	}
}

void FTrueP2PProtocol::BroadcastMemberList()
{
	for (const FTrueP2PMember& Member : Membership.GetList().Members)
	{
		const int32 LinkId = Member.PeerId == GetLocalPeerId() ? INDEX_NONE : FindLinkTo(Member.PeerId);
		if (LinkId != INDEX_NONE)
		{
			SendMemberList(LinkId);
		}
	}
}

void FTrueP2PProtocol::HandleListenOpened(const FString& InLocalAddress, double NowSeconds)
{
	LocalAddress = InLocalAddress;
	if (GetState() == ETrueP2PSessionState::Starting)
	{
		Membership.InitializeAsFirst(LocalAddress, Config.MaxPlayers);
		bMembershipReady = true;
		Clock.BecomeReference(NowSeconds);
		Integrity.Initialize(GetLocalPeerId(), NowSeconds, Config.Integrity);
		Values.Initialize(GetLocalPeerId(), Config.IntegrityValueIntervalSeconds);
		LastRepresentative = GetLocalPeerId();
		ChangeState(ETrueP2PSessionInput::ListenOpened);
		Emit(MakeEvent(ETrueP2PProtocolEventType::MembersChanged, GetLocalPeerId()));
		Emit(MakeEvent(ETrueP2PProtocolEventType::SessionReady, GetLocalPeerId()));
		return;
	}
	if (GetState() == ETrueP2PSessionState::Joining)
	{
		RequestConnect(EntranceAddress);
	}
}

void FTrueP2PProtocol::HandleListenFailed(const FString& Detail, double NowSeconds)
{
	EmitError(FTrueP2PError::Make(ETrueP2PError::ListenFailed, FTrueP2PPeerId(), Detail));
	const bool bTraveling = GetState() == ETrueP2PSessionState::Traveling;
	EndSession(bTraveling ? ETrueP2PSessionEndReason::ConnectionLost : ETrueP2PSessionEndReason::JoinFailed);
}

void FTrueP2PProtocol::HandleLinkOpened(int32 LinkId, int32 ConnectId, const FString& RemoteHost, double NowSeconds)
{
	FTrueP2PLink& Link = Links.Add(LinkId);
	Link.LinkId = LinkId;
	Link.RemoteHost = RemoteHost;
	FString Target;
	if (ConnectId == INDEX_NONE || !PendingConnects.RemoveAndCopyValue(ConnectId, Target))
	{
		// 相手のピアがつないできた接続。相手のピアの Hello を待つ。
		return;
	}
	Link.bOutgoing = true;
	Link.TargetAddress = Target;
	SendMessage(LinkId, FTrueP2PHelloMessage{ TrueP2P::ProtocolVersion, Config.Mode, GetLocalPeerId(), LocalAddress });
}

void FTrueP2PProtocol::HandleConnectFailed(int32 ConnectId, double NowSeconds, ETrueP2PError Reason)
{
	FString Target;
	PendingConnects.RemoveAndCopyValue(ConnectId, Target);
	if (GetState() == ETrueP2PSessionState::Joining && Target == EntranceAddress && !GrantedPeerId.IsValid())
	{
		// 理由のある断りは、再接続しても変わらない。つながらなかっただけのときに、再接続する。
		if (Reason == ETrueP2PError::ConnectFailed && ScheduleEntranceRetry(NowSeconds))
		{
			return;
		}
		EmitError(FTrueP2PError::Make(Reason, FTrueP2PPeerId(), Target));
		EndSession(ETrueP2PSessionEndReason::JoinFailed);
	}
}

void FTrueP2PProtocol::HandleLinkClosed(int32 LinkId, double NowSeconds)
{
	FTrueP2PLink Link;
	if (!Links.RemoveAndCopyValue(LinkId, Link))
	{
		return;
	}
	const bool bEntrance = GetState() == ETrueP2PSessionState::Joining && Link.bOutgoing && Link.TargetAddress == EntranceAddress;
	if (bEntrance && !GrantedPeerId.IsValid())
	{
		// 参加先は一度つながった。代表ピアがマップを移ると、リッスンを閉じて開き直す。閉じてから少しの間は再接続する。
		EntranceRetryUntilSeconds = FMath::Max(EntranceRetryUntilSeconds, NowSeconds + TrueP2P::EntranceRetrySeconds);
		if (ScheduleEntranceRetry(NowSeconds))
		{
			return;
		}
		EmitError(FTrueP2PError::Make(ETrueP2PError::ConnectFailed, FTrueP2PPeerId(), TEXT("The entrance closed the link.")));
		EndSession(ETrueP2PSessionEndReason::JoinFailed);
		return;
	}
	// そのピアへの接続が全部閉じたら、そのピアのメッセージはもう届かない。生存監視がネットワーク分断の手続きを始める。
	if (Link.PeerId.IsValid() && FindLinkTo(Link.PeerId) == INDEX_NONE && GetState() == ETrueP2PSessionState::Ready)
	{
		LinkLostPeers.Add(Link.PeerId);
	}
}

void FTrueP2PProtocol::HandleBytes(int32 LinkId, TConstArrayView<uint8> Bytes, double NowSeconds)
{
	FTrueP2PLink* Link = Links.Find(LinkId);
	if (!Link)
	{
		// 自分が切った接続には、切る前に送られたものが同じフレームに届くことがある。それは捨てる。
		if (!ClosedLinkIds.Contains(LinkId))
		{
			EmitError(FTrueP2PError::Make(ETrueP2PError::BadMessage, FTrueP2PPeerId(), TEXT("Bytes on an unknown link.")));
		}
		return;
	}
	const TTrueP2PResult<FTrueP2PMessage> Decoded = TrueP2P::DecodeMessage(Bytes, Link->PeerId);
	if (Decoded.IsError())
	{
		EmitError(Decoded.GetError());
		return;
	}
	if (Link->PeerId.IsValid())
	{
		LastHeardSeconds.Add(Link->PeerId, NowSeconds);
	}
	Dispatch(*Link, Decoded.GetValue(), NowSeconds);
}
