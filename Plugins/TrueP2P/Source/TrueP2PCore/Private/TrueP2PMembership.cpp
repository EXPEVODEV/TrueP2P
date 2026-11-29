#include "TrueP2PMembership.h"

void FTrueP2PMembership::InitializeAsFirst(const FString& LocalAddress, int32 InMaxPlayers)
{
	MaxPlayers = FMath::Clamp(InMaxPlayers, 1, MaxPeers);
	LocalPeerId = FTrueP2PPeerId(0);
	Departed.Reset();
	bLocalJoined = true;
	List = FTrueP2PMemberList();
	List.Representative = LocalPeerId;
	List.Version = 1;
	List.NextPeerId = 1;
	List.Members.Add({ LocalPeerId, 0, LocalAddress, true });
}

FTrueP2PStatus FTrueP2PMembership::InitializeAsJoiner(FTrueP2PPeerId InLocalPeerId, const FTrueP2PMemberList& InList, int32 InMaxPlayers)
{
	if (!InList.Contains(InLocalPeerId))
	{
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, InLocalPeerId, TEXT("The member list does not contain the joining peer."));
	}
	MaxPlayers = FMath::Clamp(InMaxPlayers, 1, MaxPeers);
	LocalPeerId = InLocalPeerId;
	Departed.Reset();
	bLocalJoined = false;
	List = InList;
	RememberLocalJoined();
	return FTrueP2PStatus::Ok();
}

TTrueP2PResult<FTrueP2PMember> FTrueP2PMembership::AdmitPeer(const FString& Address)
{
	if (!IsRepresentative())
	{
		return FTrueP2PError::Make(ETrueP2PError::NotRepresentative, LocalPeerId);
	}
	const int32 Seat = FindFreeSeat();
	if (List.Members.Num() >= MaxPlayers || Seat == INDEX_NONE)
	{
		return FTrueP2PError::Make(ETrueP2PError::SessionFull, FTrueP2PPeerId(), FString::Printf(TEXT("max=%d"), MaxPlayers));
	}
	const FTrueP2PMember Member{ FTrueP2PPeerId(List.NextPeerId), Seat, Address, false };
	List.NextPeerId += 1;
	List.Version += 1;
	List.Members.Add(Member);
	return TTrueP2PResult<FTrueP2PMember>::Ok(Member);
}

FTrueP2PStatus FTrueP2PMembership::CompleteJoin(FTrueP2PPeerId PeerId)
{
	if (!IsRepresentative())
	{
		return FTrueP2PError::Make(ETrueP2PError::NotRepresentative, LocalPeerId);
	}
	FTrueP2PMember* Member = List.Members.FindByPredicate([PeerId](const FTrueP2PMember& Each) { return Each.PeerId == PeerId; });
	if (!Member)
	{
		return FTrueP2PError::Make(ETrueP2PError::MeshIncomplete, PeerId, TEXT("The joining peer is no longer in the member list."));
	}
	if (!Member->bJoined)
	{
		Member->bJoined = true;
		List.Version += 1;
	}
	return FTrueP2PStatus::Ok();
}

FTrueP2PStatus FTrueP2PMembership::RemovePeers(TConstArrayView<FTrueP2PPeerId> PeerIds)
{
	if (!IsRepresentative())
	{
		return FTrueP2PError::Make(ETrueP2PError::NotRepresentative, LocalPeerId);
	}
	const int32 Removed = List.Members.RemoveAll([PeerIds](const FTrueP2PMember& Member) { return PeerIds.Contains(Member.PeerId); });
	if (Removed > 0)
	{
		List.Version += 1;
	}
	for (const FTrueP2PPeerId PeerId : PeerIds)
	{
		Departed.Add(PeerId);
	}
	return FTrueP2PStatus::Ok();
}

TTrueP2PResult<bool> FTrueP2PMembership::ApplyMemberList(const FTrueP2PMemberList& InList)
{
	if (!InList.IsNewerThan(List))
	{
		return TTrueP2PResult<bool>::Ok(false);
	}
	if (!InList.Contains(LocalPeerId))
	{
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, LocalPeerId, TEXT("A newer member list does not contain this peer."));
	}
	List = InList;
	RememberLocalJoined();
	return TTrueP2PResult<bool>::Ok(true);
}

bool FTrueP2PMembership::MarkDeparted(FTrueP2PPeerId PeerId)
{
	Departed.Add(PeerId);
	return TakeOverIfNeeded();
}

bool FTrueP2PMembership::TakeOverIfNeeded()
{
	if (!IsRepresentative() || List.Representative == LocalPeerId)
	{
		return false;
	}
	TakeOverAsRepresentative();
	return true;
}

bool FTrueP2PMembership::IsRepresentative() const
{
	return bLocalJoined && GetRepresentative() == LocalPeerId;
}

FTrueP2PPeerId FTrueP2PMembership::GetRepresentative() const
{
	// 参加の途中のピアも数える。参加が済んだかどうかのフラグはピアによって古いことがあり、印で飛ばすと代表ピアが2ピアになりうる。
	// 参加の途中のピアが一番古く残ったときは、そのピアは代表ピアとして動かず、参加の待ち時間が切れて離脱する。
	for (const FTrueP2PMember& Member : List.Members)
	{
		if (!Departed.Contains(Member.PeerId))
		{
			return Member.PeerId;
		}
	}
	return FTrueP2PPeerId();
}

TArray<FTrueP2PPeerId> FTrueP2PMembership::GetActivePeers() const
{
	TArray<FTrueP2PPeerId> Active;
	for (const FTrueP2PMember& Member : List.Members)
	{
		if (!Departed.Contains(Member.PeerId))
		{
			Active.Add(Member.PeerId);
		}
	}
	return Active;
}

int32 FTrueP2PMembership::FindFreeSeat() const
{
	for (int32 Seat = 0; Seat < MaxPlayers; ++Seat)
	{
		if (!List.Members.ContainsByPredicate([Seat](const FTrueP2PMember& Member) { return Member.Seat == Seat; }))
		{
			return Seat;
		}
	}
	return INDEX_NONE;
}

void FTrueP2PMembership::TakeOverAsRepresentative()
{
	const TSet<FTrueP2PPeerId>& DepartedPeers = Departed;
	// 参加の途中のピアは外さない。参加が済んだフラグはピアによって古いことがあり、印で外すと参加が済んだピアまで外してしまう。
	// 本当に参加の途中のピアは、待ち時間が切れて自分で離脱する。参加が済んでいるピアは、印の無い一覧を受けたら参加の済んだ知らせを送り直す。
	List.Members.RemoveAll([&DepartedPeers](const FTrueP2PMember& Member) { return DepartedPeers.Contains(Member.PeerId); });
	List.Representative = LocalPeerId;
	// 自分の参加が済んだフラグは、ローカルの状態を正とする。古い一覧から引き継ぐとフラグが欠けていることがある。
	if (FTrueP2PMember* Self = List.Members.FindByPredicate([LocalId = LocalPeerId](const FTrueP2PMember& Member) { return Member.PeerId == LocalId; }))
	{
		Self->bJoined = true;
	}
	List.Version += 1;
}

void FTrueP2PMembership::RememberLocalJoined()
{
	const FTrueP2PMember* Self = List.Find(LocalPeerId);
	bLocalJoined |= Self && Self->bJoined;
}
