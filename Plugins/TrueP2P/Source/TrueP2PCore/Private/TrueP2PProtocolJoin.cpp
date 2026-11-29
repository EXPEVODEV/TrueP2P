// 制御の手続きのうち、ハンドシェイク、参加、一覧、離脱。
#include "TrueP2PProtocol.h"

namespace TrueP2P::ProtocolJoin
{
	static FTrueP2PProtocolEvent MakePeerEvent(ETrueP2PProtocolEventType Type, FTrueP2PPeerId PeerId)
	{
		FTrueP2PProtocolEvent Event;
		Event.Type = Type;
		Event.PeerId = PeerId;
		return Event;
	}
}

using namespace TrueP2P::ProtocolJoin;

void FTrueP2PProtocol::Dispatch(FTrueP2PLink& Link, const FTrueP2PMessage& Message, double NowSeconds)
{
	if (const FTrueP2PHelloMessage* Hello = Message.TryGet<FTrueP2PHelloMessage>()) { HandleHello(Link, *Hello, NowSeconds); return; }
	if (const FTrueP2PWelcomeMessage* Welcome = Message.TryGet<FTrueP2PWelcomeMessage>()) { HandleWelcome(Link, *Welcome); return; }
	if (const FTrueP2PRejectMessage* Reject = Message.TryGet<FTrueP2PRejectMessage>()) { HandleReject(Link, *Reject, NowSeconds); return; }
	if (!Link.PeerId.IsValid() && !Link.bNewcomer && !Link.bWelcomed)
	{
		// ハンドシェイクの前の接続から、ハンドシェイク以外は受けない。
		EmitError(FTrueP2PError::Make(ETrueP2PError::BadMessage, FTrueP2PPeerId(), TEXT("Message before Hello.")));
		return;
	}
	if (const FTrueP2PJoinRequestMessage* Request = Message.TryGet<FTrueP2PJoinRequestMessage>()) { HandleJoinRequest(Link, *Request, NowSeconds); return; }
	if (const FTrueP2PJoinGrantMessage* Grant = Message.TryGet<FTrueP2PJoinGrantMessage>()) { HandleJoinGrant(Link, *Grant, NowSeconds); return; }
	if (const FTrueP2PMemberListMessage* Part = Message.TryGet<FTrueP2PMemberListMessage>()) { HandleMemberList(Link, *Part, NowSeconds); return; }
	if (const FTrueP2PMemberListAckMessage* Ack = Message.TryGet<FTrueP2PMemberListAckMessage>()) { HandleMemberListAck(Link, *Ack, NowSeconds); return; }
	if (Message.IsType<FTrueP2PJoinReadyMessage>()) { HandleJoinReady(Link, NowSeconds); return; }
	if (const FTrueP2PJoinCompleteMessage* Complete = Message.TryGet<FTrueP2PJoinCompleteMessage>()) { HandleJoinComplete(Link, *Complete, NowSeconds); return; }
	if (Message.IsType<FTrueP2PLeaveMessage>()) { HandleLeave(Link, NowSeconds); return; }
	if (const FTrueP2PVisibilityMessage* Visibility = Message.TryGet<FTrueP2PVisibilityMessage>()) { HandleVisibility(Link, *Visibility, NowSeconds); return; }
	if (const FTrueP2PTravelMessage* Travel = Message.TryGet<FTrueP2PTravelMessage>()) { HandleTravel(Link, *Travel, NowSeconds); return; }
	if (const FTrueP2PTimeRequestMessage* TimeRequest = Message.TryGet<FTrueP2PTimeRequestMessage>()) { HandleTimeRequest(Link, *TimeRequest, NowSeconds); return; }
	if (const FTrueP2PTimeReplyMessage* TimeReply = Message.TryGet<FTrueP2PTimeReplyMessage>()) { HandleTimeReply(Link, *TimeReply, NowSeconds); return; }
	HandleIntegrityMessage(Link, Message, NowSeconds);
}

void FTrueP2PProtocol::HandleHello(FTrueP2PLink& Link, const FTrueP2PHelloMessage& Hello, double NowSeconds)
{
	const TOptional<ETrueP2PError> Mismatch = Hello.ProtocolVersion != TrueP2P::ProtocolVersion ? ETrueP2PError::VersionMismatch
		: Hello.Mode != Config.Mode ? TOptional<ETrueP2PError>(ETrueP2PError::ModeMismatch) : TOptional<ETrueP2PError>();
	if (Mismatch.IsSet())
	{
		SendMessage(Link.LinkId, FTrueP2PRejectMessage{ Mismatch.GetValue() });
		return;
	}
	if (Hello.PeerId.IsValid())
	{
		// ピアどうしの接続。後から一覧で確かめ、一覧にいないピアの接続は切る。
		Link.PeerId = Hello.PeerId;
		Link.bNewcomer = false;
		LinkLostPeers.Remove(Hello.PeerId);
		SendMessage(Link.LinkId, FTrueP2PWelcomeMessage{ GetLocalPeerId() });
		FTrueP2PProtocolEvent Event = MakePeerEvent(ETrueP2PProtocolEventType::LinkIdentified, Hello.PeerId);
		Event.LinkId = Link.LinkId;
		Emit(Event);
		SyncMemberListTo(Link.LinkId, Hello.PeerId);
		CheckMeshComplete(NowSeconds);
		return;
	}
	const FString Address = Config.ResolveAddress ? Config.ResolveAddress(Hello.Address, Link.RemoteHost) : Hello.Address;
	const bool bFull = GetJoinedPeers().Num() >= Config.MaxPlayers || Membership.GetList().Members.Num() >= Config.MaxPlayers;
	const bool bBusy = !bMembershipReady || !Membership.IsLocalJoined();
	const TOptional<ETrueP2PError> Refusal = bBusy ? ETrueP2PError::MeshIncomplete
		: BannedAddresses.Contains(Address) ? TOptional<ETrueP2PError>(ETrueP2PError::Banned)
		: bFull ? TOptional<ETrueP2PError>(ETrueP2PError::SessionFull) : TOptional<ETrueP2PError>();
	if (Refusal.IsSet())
	{
		SendMessage(Link.LinkId, FTrueP2PRejectMessage{ Refusal.GetValue() });
		return;
	}
	Link.bNewcomer = true;
	Link.NewcomerAddress = Address;
	SendMessage(Link.LinkId, FTrueP2PWelcomeMessage{ GetLocalPeerId() });
	if (IsRepresentative())
	{
		AdmitNewcomer(Address, NowSeconds);
		return;
	}
	SendToMember(GetRepresentative(), FTrueP2PJoinRequestMessage{ Address });
}

void FTrueP2PProtocol::HandleWelcome(FTrueP2PLink& Link, const FTrueP2PWelcomeMessage& Welcome)
{
	Link.bWelcomed = true;
	FTrueP2PPeerId PeerId = Welcome.PeerId;
	if (bMembershipReady && !PeerId.IsValid())
	{
		// まだIDの無い新しいピアへつないだ。一覧の接続先からIDを引く。
		const FTrueP2PMember* Member = Membership.GetList().Members.FindByPredicate([&Link](const FTrueP2PMember& Each) { return Each.Address == Link.TargetAddress; });
		PeerId = Member ? Member->PeerId : PeerId;
	}
	Link.PeerId = PeerId;
	if (PeerId.IsValid())
	{
		LinkLostPeers.Remove(PeerId);
		FTrueP2PProtocolEvent Event = MakePeerEvent(ETrueP2PProtocolEventType::LinkIdentified, PeerId);
		Event.LinkId = Link.LinkId;
		Emit(Event);
		SyncMemberListTo(Link.LinkId, PeerId);
	}
}

void FTrueP2PProtocol::SyncMemberListTo(int32 LinkId, FTrueP2PPeerId PeerId)
{
	// 再接続したピアへ、代表ピアが今の一覧を送る。マップを移る間に閉じた接続で、一覧や受け取りの知らせが消えているため。
	// 1ピアだけ遅れて移ったピアは、その間に複製された一覧を受けていない。受けたピアは同じ版でも受け取りを返す。
	const bool bMember = Membership.GetList().Contains(PeerId);
	if (IsRepresentative() && Membership.IsLocalJoined() && PeerId != GetLocalPeerId() && bMember)
	{
		SendMemberList(LinkId);
	}
}

void FTrueP2PProtocol::HandleReject(FTrueP2PLink& Link, const FTrueP2PRejectMessage& Reject, double NowSeconds)
{
	const bool bJoining = GetState() == ETrueP2PSessionState::Joining || GetState() == ETrueP2PSessionState::Connecting;
	// 参加先がまだ再接続している途中なら、断られても少し後に再接続する。マップを移った直後の代表ピアがこれを返す。
	const bool bBusyEntrance = Reject.Reason == ETrueP2PError::MeshIncomplete && GetState() == ETrueP2PSessionState::Joining && !GrantedPeerId.IsValid()
		&& Link.bOutgoing && Link.TargetAddress == EntranceAddress;
	if (bBusyEntrance && ScheduleEntranceRetry(NowSeconds))
	{
		DropLink(Link.LinkId);
		return;
	}
	if (bJoining && !Membership.IsLocalJoined())
	{
		EmitError(FTrueP2PError::Make(Reject.Reason, Link.PeerId));
		EndSession(ETrueP2PSessionEndReason::JoinFailed);
	}
}

bool FTrueP2PProtocol::ScheduleEntranceRetry(double NowSeconds)
{
	if (NowSeconds >= EntranceRetryUntilSeconds)
	{
		return false;
	}
	if (EntranceRetryAtSeconds < 0.0)
	{
		EntranceRetryAtSeconds = NowSeconds + TrueP2P::EntranceRetryIntervalSeconds;
	}
	return true;
}

void FTrueP2PProtocol::TickEntranceRetry(double NowSeconds)
{
	const bool bWaiting = GetState() == ETrueP2PSessionState::Joining && !GrantedPeerId.IsValid() && EntranceRetryAtSeconds >= 0.0;
	if (!bWaiting || NowSeconds < EntranceRetryAtSeconds || HasOutgoingTo(EntranceAddress) || PendingConnects.FindKey(EntranceAddress))
	{
		return;
	}
	EntranceRetryAtSeconds = -1.0;
	RequestConnect(EntranceAddress);
}

void FTrueP2PProtocol::HandleJoinRequest(FTrueP2PLink& Link, const FTrueP2PJoinRequestMessage& Request, double NowSeconds)
{
	if (!IsRepresentative())
	{
		// 代表ピアが替わった直後に届いた。自分が知る代表ピアへ回す。代表ピアは全ピアで同じなので回り続けない。
		SendToMember(GetRepresentative(), Request);
		return;
	}
	AdmitNewcomer(Request.Address, NowSeconds);
}

void FTrueP2PProtocol::AdmitNewcomer(const FString& Address, double NowSeconds)
{
	const bool bPending = PendingJoins.ContainsByPredicate([&Address](const FTrueP2PPendingJoin& Each) { return Each.Address == Address; });
	const bool bMember = Membership.GetList().Members.ContainsByPredicate([&Address](const FTrueP2PMember& Each) { return Each.Address == Address; });
	if (bPending || bMember || BannedAddresses.Contains(Address))
	{
		return;
	}
	const FTrueP2PMemberList Previous = Membership.GetList();
	const TTrueP2PResult<FTrueP2PMember> Admitted = Membership.AdmitPeer(Address);
	if (Admitted.IsError())
	{
		EmitError(Admitted.GetError());
		return;
	}
	PendingJoins.Add({ Admitted.GetValue().PeerId, Address, Membership.GetList(), NowSeconds, false });
	BroadcastMemberList();
	AfterListChanged(Previous, NowSeconds);
	TryGrantPending(NowSeconds);
}

bool FTrueP2PProtocol::IsAckedByAll(const FTrueP2PMemberList& Required) const
{
	for (const FTrueP2PMember& Member : Membership.GetList().Members)
	{
		const bool bSkip = Member.PeerId == GetLocalPeerId() || !Member.bJoined || Membership.IsDeparted(Member.PeerId);
		const FTrueP2PMemberList* Seen = Acked.Find(Member.PeerId);
		if (!bSkip && (!Seen || Required.IsNewerThan(*Seen)))
		{
			return false;
		}
	}
	return true;
}

void FTrueP2PProtocol::TryGrantPending(double NowSeconds)
{
	for (FTrueP2PPendingJoin& Pending : PendingJoins)
	{
		const int32 LinkId = GetOutgoingLinkOf(Pending.PeerId);
		const bool bReady = !Pending.bGranted && Membership.GetList().Contains(Pending.PeerId) && LinkId != INDEX_NONE && IsAckedByAll(Pending.AdmittedIn);
		if (bReady)
		{
			// 全ピアが新しい一覧を受けてから、IDを渡す。次の代表ピアが次に割り当てるIDを必ず知っているようにするため。
			Pending.bGranted = true;
			SendMessage(LinkId, FTrueP2PJoinGrantMessage{ Pending.PeerId });
			SendMemberList(LinkId);
		}
	}
}

void FTrueP2PProtocol::HandleJoinGrant(FTrueP2PLink& Link, const FTrueP2PJoinGrantMessage& Grant, double NowSeconds)
{
	if (GetState() != ETrueP2PSessionState::Joining || GrantedPeerId.IsValid())
	{
		return;
	}
	GrantedPeerId = Grant.PeerId;
	InitializeJoiner(NowSeconds);
}

void FTrueP2PProtocol::HandleMemberList(FTrueP2PLink& Link, const FTrueP2PMemberListMessage& Part, double NowSeconds)
{
	const TTrueP2PResult<TOptional<FTrueP2PMemberList>> Added = Assembler.AddPart(Part);
	if (Added.IsError())
	{
		EmitError(Added.GetError());
		return;
	}
	if (!Added.GetValue().IsSet())
	{
		return;
	}
	if (!bMembershipReady)
	{
		PendingInitialList = Added.GetValue().GetValue();
		InitializeJoiner(NowSeconds);
		return;
	}
	AdoptMemberList(Added.GetValue().GetValue(), NowSeconds);
}

void FTrueP2PProtocol::InitializeJoiner(double NowSeconds)
{
	if (!GrantedPeerId.IsValid() || !PendingInitialList.IsSet() || bMembershipReady)
	{
		return;
	}
	const FTrueP2PStatus Status = Membership.InitializeAsJoiner(GrantedPeerId, PendingInitialList.GetValue(), Config.MaxPlayers);
	if (Status.IsError())
	{
		EmitError(Status.GetError());
		EndSession(ETrueP2PSessionEndReason::JoinFailed);
		return;
	}
	bMembershipReady = true;
	PendingInitialList.Reset();
	Integrity.Initialize(GetLocalPeerId(), NowSeconds, Config.Integrity);
	Values.Initialize(GetLocalPeerId(), Config.IntegrityValueIntervalSeconds);
	for (const FTrueP2PMember& Member : Membership.GetList().Members)
	{
		Integrity.AddPeer(Member.PeerId, NowSeconds);
	}
	Clock.FollowNewReference(NowSeconds);
	LastRepresentative = GetRepresentative();
	MeshWaitStartedAtSeconds = NowSeconds;
	ChangeState(ETrueP2PSessionInput::MemberListReceived);
	Emit(MakePeerEvent(ETrueP2PProtocolEventType::MembersChanged, GetLocalPeerId()));
	// 参加先へつないだ接続は、IDの無いうちにハンドシェイクした。IDが決まったのでハンドシェイクし直し、相手のピアの側でもどのピアの接続かを決めさせる。
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		if (Pair.Value.bOutgoing && Pair.Value.bWelcomed)
		{
			SendMessage(Pair.Key, FTrueP2PHelloMessage{ TrueP2P::ProtocolVersion, Config.Mode, GetLocalPeerId(), LocalAddress });
		}
	}
	SendToMember(GetRepresentative(), FTrueP2PMemberListAckMessage{ Membership.GetList().Representative, Membership.GetList().Version });
	ConnectToMissingMembers(NowSeconds);
	CheckMeshComplete(NowSeconds);
}

void FTrueP2PProtocol::AdoptMemberList(const FTrueP2PMemberList& List, double NowSeconds)
{
	const FTrueP2PMemberList Previous = Membership.GetList();
	const TTrueP2PResult<bool> Applied = Membership.ApplyMemberList(List);
	if (Applied.IsError())
	{
		// 新しい一覧に自分がいない。参加の途中なら参加の失敗、参加の後ならキックされた。
		EmitError(Applied.GetError());
		EndSession(Membership.IsLocalJoined() ? ETrueP2PSessionEndReason::ConnectionLost : ETrueP2PSessionEndReason::JoinFailed);
		return;
	}
	if (!Applied.GetValue())
	{
		// 同じ版を受け直した。受け取りの知らせが消えていたかもしれないので、もう一度返す。
		const bool bSame = List.Version == Membership.GetList().Version && List.Representative == Membership.GetList().Representative;
		if (bSame)
		{
			SendToMember(List.Representative, FTrueP2PMemberListAckMessage{ List.Representative, List.Version });
		}
		return;
	}
	SendToMember(List.Representative, FTrueP2PMemberListAckMessage{ List.Representative, List.Version });
	ResendJoinReadyIfForgotten();
	AfterListChanged(Previous, NowSeconds);
	if (Membership.TakeOverIfNeeded())
	{
		BroadcastMemberList();
	}
}

void FTrueP2PProtocol::ResendJoinReadyIfForgotten()
{
	// 新しい代表ピアが古い一覧から引き継ぐと、参加の済んだ自分のフラグが欠けていることがある。
	const FTrueP2PMember* Self = Membership.GetList().Find(GetLocalPeerId());
	if (Self && !Self->bJoined && Membership.IsLocalJoined())
	{
		SendToMember(Membership.GetList().Representative, FTrueP2PJoinReadyMessage());
	}
}

void FTrueP2PProtocol::AfterListChanged(const FTrueP2PMemberList& Previous, double NowSeconds)
{
	for (const FTrueP2PMember& Member : Previous.Members)
	{
		if (!Membership.GetList().Contains(Member.PeerId))
		{
			AnnounceDeparted(Member.PeerId, LeftReasons.FindRef(Member.PeerId), Member.Address);
		}
	}
	for (const FTrueP2PMember& Member : Membership.GetList().Members)
	{
		if (!Previous.Contains(Member.PeerId))
		{
			Integrity.AddPeer(Member.PeerId, NowSeconds);
		}
	}
	ConnectToMissingMembers(NowSeconds);
	Emit(MakePeerEvent(ETrueP2PProtocolEventType::MembersChanged, GetLocalPeerId()));
	AfterRepresentativeMaybeChanged(NowSeconds);
}

void FTrueP2PProtocol::AnnounceDeparted(FTrueP2PPeerId PeerId, ETrueP2PPeerLeftReason Reason, const FString& Address)
{
	// 代表ピアが先にそのピアを一覧から外したとき、自分の照会が過半数に達していれば、キックの知らせを送ってから外す。
	// 外されるピアは過半数から知らせを受けて Kicked で外れる。知らせが足りないと、接続が切れて Isolated になる。
	for (const FTrueP2PIntegrityKick& Kick : Integrity.DecideKicksAbout(PeerId))
	{
		EmitIntegrityStep(TEXT("decided"), Kick.Suspect, GetLocalPeerId(), Kick.Kind, false);
		SendToMember(Kick.Suspect, FTrueP2PKickMessage{ Kick });
		if (!Address.IsEmpty())
		{
			BannedAddresses.Add(Address);
		}
		if (AnnouncedJoined.Contains(PeerId) && Reason != ETrueP2PPeerLeftReason::Kicked)
		{
			FTrueP2PProtocolEvent Event;
			Event.Type = ETrueP2PProtocolEventType::PeerKicked;
			Event.PeerId = PeerId;
			Event.Kind = Kick.Kind;
			Event.Map = Address;
			Emit(Event);
		}
		Reason = ETrueP2PPeerLeftReason::Kicked;
	}
	if (AnnouncedJoined.Remove(PeerId) > 0)
	{
		FTrueP2PProtocolEvent Event = MakePeerEvent(ETrueP2PProtocolEventType::PeerLeft, PeerId);
		Event.LeftReason = Reason;
		Emit(Event);
	}
	Integrity.RemovePeer(PeerId);
	Values.RemovePeer(PeerId);
	CloseLinksOf(PeerId);
	LastHeardSeconds.Remove(PeerId);
	LinkLostPeers.Remove(PeerId);
	FollowingPeers.Remove(PeerId);
	Reports.Remove(PeerId);
	Acked.Remove(PeerId);
	PendingJoins.RemoveAll([PeerId](const FTrueP2PPendingJoin& Each) { return Each.PeerId == PeerId; });
}

void FTrueP2PProtocol::AfterRepresentativeMaybeChanged(double NowSeconds)
{
	const FTrueP2PPeerId Current = GetRepresentative();
	if (Current == LastRepresentative)
	{
		return;
	}
	FTrueP2PProtocolEvent Event = MakePeerEvent(ETrueP2PProtocolEventType::RepresentativeChanged, Current);
	Event.OtherPeerId = LastRepresentative;
	Emit(Event);
	LastRepresentative = Current;
	// 新しい代表ピアは自分の見積もった値から続け、他のピアは新しい代表ピアに合わせ直す。
	if (Current == GetLocalPeerId())
	{
		Clock.BecomeReference(NowSeconds);
		return;
	}
	Clock.FollowNewReference(NowSeconds);
	NextTimeRequestSeconds = NowSeconds;
}

void FTrueP2PProtocol::HandleMemberListAck(FTrueP2PLink& Link, const FTrueP2PMemberListAckMessage& Ack, double NowSeconds)
{
	FTrueP2PMemberList Header;
	Header.Representative = Ack.Representative;
	Header.Version = Ack.Version;
	const FTrueP2PMemberList* Previous = Acked.Find(Link.PeerId);
	if (!Previous || Header.IsNewerThan(*Previous))
	{
		Acked.Add(Link.PeerId, Header);
	}
	TryGrantPending(NowSeconds);
}

void FTrueP2PProtocol::HandleJoinReady(FTrueP2PLink& Link, double NowSeconds)
{
	if (!IsRepresentative())
	{
		return;
	}
	if (!Link.PeerId.IsValid() && Link.bNewcomer)
	{
		// 参加先へ再接続したピアは、IDをもらう前に張った接続で知らせてくることがある。接続のアドレスから一覧のピアを引く。
		const FTrueP2PMember* Member = Membership.GetList().Members.FindByPredicate([&Link](const FTrueP2PMember& Each) { return Each.Address == Link.NewcomerAddress; });
		Link.PeerId = Member ? Member->PeerId : Link.PeerId;
	}
	const FTrueP2PMemberList Previous = Membership.GetList();
	const FTrueP2PStatus Status = Membership.CompleteJoin(Link.PeerId);
	if (Status.IsError())
	{
		EmitError(Status.GetError());
		return;
	}
	PendingJoins.RemoveAll([&Link](const FTrueP2PPendingJoin& Each) { return Each.PeerId == Link.PeerId; });
	if (Membership.GetList().Version != Previous.Version)
	{
		BroadcastMemberList();
		AfterListChanged(Previous, NowSeconds);
	}
	// 参加の済んだ全ピアへ送る。今参加の済んだピア本人も入る。そのピアは、代表ピアの今のマップと違えば後から移る。
	SendToJoined(FTrueP2PJoinCompleteMessage{ Link.PeerId, TravelMap, TravelOptions, TravelGeneration });
	MarkFollowing(Link.PeerId, TravelGeneration, NowSeconds);
	if (!AnnouncedJoined.Contains(Link.PeerId))
	{
		AnnouncedJoined.Add(Link.PeerId);
		LastHeardSeconds.Add(Link.PeerId, NowSeconds);
		Emit(MakePeerEvent(ETrueP2PProtocolEventType::PeerJoined, Link.PeerId));
	}
}

void FTrueP2PProtocol::HandleJoinComplete(FTrueP2PLink& Link, const FTrueP2PJoinCompleteMessage& Complete, double NowSeconds)
{
	if (Complete.PeerId != GetLocalPeerId())
	{
		if (Membership.IsLocalJoined() && !AnnouncedJoined.Contains(Complete.PeerId))
		{
			AnnouncedJoined.Add(Complete.PeerId);
			LastHeardSeconds.Add(Complete.PeerId, NowSeconds);
			Emit(MakePeerEvent(ETrueP2PProtocolEventType::PeerJoined, Complete.PeerId));
		}
		MarkFollowing(Complete.PeerId, Complete.Generation, NowSeconds);
		return;
	}
	if (GetState() == ETrueP2PSessionState::Connecting)
	{
		BecomeReady(NowSeconds);
	}
	// 参加の途中で代表ピアが移っていたら、ここで追いかける。移動の知らせは参加の済んだピアにしか届かないため。
	// 一覧で自分の参加のフラグを先に受けて、もう Ready のこともある。どちらでも追いかける。
	FollowTravel(Link.PeerId, Complete.Map, Complete.Options, Complete.Generation);
}

void FTrueP2PProtocol::MarkFollowing(FTrueP2PPeerId PeerId, uint32 Generation, double NowSeconds)
{
	// 移った後に参加したピアは、参加が済むとひとりで代表ピアのマップへ移り、その間は接続が全部閉じる。
	// 移る間に見えないピアとして扱うと、マップを開くのにネットワーク分断の猶予より長くかかったとき、一覧から外してしまう。
	// 戻ってからも、全ピアと再接続して通信が届き始めるまでは見えないピアに見える。参加の待つ時間の上限までは、見えているピアとして扱う。
	if (Generation == 0 || !PeerId.IsValid() || PeerId == GetLocalPeerId())
	{
		return;
	}
	FollowingPeers.Add(PeerId, NowSeconds + Config.JoinTimeoutSeconds);
}

void FTrueP2PProtocol::BecomeReady(double NowSeconds)
{
	// 参加が済んだか、マップ移動の後に全ピアと再接続した。今いる参加の済んだピアを、離脱したら知らせる相手として覚える。
	// 一覧で自分の参加のフラグを先に受けることも、JoinComplete を先に受けることもある。どちらでもここを通る。
	for (const FTrueP2PPeerId PeerId : GetJoinedPeers())
	{
		AnnouncedJoined.Add(PeerId);
		LastHeardSeconds.Add(PeerId, NowSeconds);
	}
	AnnouncedJoined.Remove(GetLocalPeerId());
	ChangeState(ETrueP2PSessionInput::MeshComplete);
	Emit(MakePeerEvent(ETrueP2PProtocolEventType::SessionReady, GetLocalPeerId()));
}

void FTrueP2PProtocol::HandleLeave(FTrueP2PLink& Link, double NowSeconds)
{
	DepartPeers({ Link.PeerId }, ETrueP2PPeerLeftReason::Left, NowSeconds);
}

void FTrueP2PProtocol::DepartPeers(const TArray<FTrueP2PPeerId>& PeerIds, ETrueP2PPeerLeftReason Reason, double NowSeconds)
{
	if (!bMembershipReady)
	{
		return;
	}
	const FTrueP2PMemberList Previous = Membership.GetList();
	bool bIssued = false;
	for (const FTrueP2PPeerId PeerId : PeerIds)
	{
		LeftReasons.FindOrAdd(PeerId, Reason);
		AnnounceDeparted(PeerId, LeftReasons.FindRef(PeerId));
		bIssued |= IsRepresentative() ? false : Membership.MarkDeparted(PeerId);
	}
	if (IsRepresentative() && Membership.RemovePeers(PeerIds).IsOk() && Membership.GetList().Version != Previous.Version)
	{
		bIssued = true;
	}
	if (bIssued)
	{
		BroadcastMemberList();
	}
	AfterListChanged(Previous, NowSeconds);
}

void FTrueP2PProtocol::ConnectToMissingMembers(double NowSeconds)
{
	if (!bMembershipReady || !IsActiveStage())
	{
		return;
	}
	for (const FTrueP2PMember& Member : Membership.GetList().Members)
	{
		const bool bSkip = Member.PeerId == GetLocalPeerId() || Membership.IsDeparted(Member.PeerId);
		// 参加先へは、使う側が渡した接続先でつないでいる。一覧の接続先と文字が違っても、同じピアへの接続は再接続しない。
		const bool bLinked = HasOutgoingTo(Member.Address) || GetOutgoingLinkOf(Member.PeerId) != INDEX_NONE || PendingConnects.FindKey(Member.Address) != nullptr;
		const double* NextAttempt = NextConnectAttemptSeconds.Find(Member.Address);
		if (bSkip || bLinked || (NextAttempt && NowSeconds < *NextAttempt))
		{
			continue;
		}
		NextConnectAttemptSeconds.Add(Member.Address, NowSeconds + Config.PeerTimeoutSeconds);
		RequestConnect(Member.Address);
	}
}

bool FTrueP2PProtocol::HasOutgoingTo(const FString& Address) const
{
	for (const TPair<int32, FTrueP2PLink>& Pair : Links)
	{
		if (Pair.Value.bOutgoing && Pair.Value.TargetAddress == Address)
		{
			return true;
		}
	}
	return false;
}

bool FTrueP2PProtocol::IsMeshComplete() const
{
	for (const FTrueP2PMember& Member : Membership.GetList().Members)
	{
		const bool bSkip = Member.PeerId == GetLocalPeerId() || !Member.bJoined || Membership.IsDeparted(Member.PeerId);
		if (bSkip)
		{
			continue;
		}
		bool bOut = false;
		bool bIn = false;
		for (const TPair<int32, FTrueP2PLink>& Pair : Links)
		{
			bOut |= Pair.Value.bOutgoing && Pair.Value.bWelcomed && Pair.Value.PeerId == Member.PeerId;
			bIn |= !Pair.Value.bOutgoing && Pair.Value.PeerId == Member.PeerId;
		}
		if (!bOut || !bIn)
		{
			return false;
		}
	}
	return true;
}

void FTrueP2PProtocol::CheckMeshComplete(double NowSeconds)
{
	if (GetState() != ETrueP2PSessionState::Connecting || !bMembershipReady || !IsMeshComplete())
	{
		return;
	}
	if (!Membership.IsLocalJoined())
	{
		if (!bJoinReadySent)
		{
			bJoinReadySent = true;
			SendToMember(GetRepresentative(), FTrueP2PJoinReadyMessage());
		}
		return;
	}
	BecomeReady(NowSeconds);
}
