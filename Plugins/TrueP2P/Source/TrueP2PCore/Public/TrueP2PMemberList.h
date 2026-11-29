// ピアの一覧。代表ピアが持ち、確実に届く経路で全ピアへ送る。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PPeerId.h"

/** ピア1つ。参加した順番はIDの大小で表す。IDは参加の順に1ずつ増え、再利用しないため。 */
struct FTrueP2PMember
{
	FTrueP2PPeerId PeerId;
	/** 0から11のシート。離脱したピアのシートは再利用する。 */
	int32 Seat = INDEX_NONE;
	/** 他のピアがこのピアへつなぐための接続先の文字列。中身はコネクターが決める。 */
	FString Address;
	/** 参加が済んだか。参加の途中のピアは代表ピアにならない。代表ピアが替わると、参加の途中のピアは外れる。 */
	bool bJoined = false;

	bool operator==(const FTrueP2PMember& Other) const { return PeerId == Other.PeerId && Seat == Other.Seat && Address == Other.Address && bJoined == Other.bJoined; }
};

/**
 * ピアの一覧と版。版は、出した代表ピアのIDと Version の組で比べる。
 * 代表ピアは常に残っている中で一番古いピアなので、後から代表ピアになるピアほどIDが大きい。
 * だから、代表ピアのIDが大きい一覧を必ず新しいとみなせば、離脱した代表ピアが最後に出した一覧に、新しい代表ピアの一覧が負けない。
 */
struct FTrueP2PMemberList
{
	/** この一覧を出した代表ピア。 */
	FTrueP2PPeerId Representative;
	/** 同じ代表ピアが出した一覧の中での版。 */
	int32 Version = 0;
	/** 次に割り当てるID。代表ピアが替わっても、新しい代表ピアが続きから割り当てられるように一覧に持たせる。 */
	int32 NextPeerId = 0;
	/** IDの小さい順。 */
	TArray<FTrueP2PMember> Members;

	bool IsNewerThan(const FTrueP2PMemberList& Other) const
	{
		return Representative != Other.Representative ? Representative.Value > Other.Representative.Value : Version > Other.Version;
	}

	const FTrueP2PMember* Find(FTrueP2PPeerId PeerId) const
	{
		return Members.FindByPredicate([PeerId](const FTrueP2PMember& Member) { return Member.PeerId == PeerId; });
	}

	bool Contains(FTrueP2PPeerId PeerId) const { return Find(PeerId) != nullptr; }

	bool operator==(const FTrueP2PMemberList& Other) const
	{
		return Representative == Other.Representative && Version == Other.Version && NextPeerId == Other.NextPeerId && Members == Other.Members;
	}
};
