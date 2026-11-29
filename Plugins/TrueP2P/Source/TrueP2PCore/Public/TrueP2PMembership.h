// ピアのID、シート、一覧の版、代表ピアを持つ。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PMemberList.h"
#include "TrueP2PResult.h"
#include "TrueP2PStatus.h"

/**
 * 一覧を書き換えてよいのは代表ピアだけ。他のピアは、届いた一覧のうち今より新しいものだけを採る。
 * 代表ピアは、参加が済んだピアのうち、離脱したと知っているピアを除いた中で、IDが一番小さいピア。全ピアが同じ一覧を持てば、通信なしで同じピアを選ぶ。
 *
 * 代表ピアが離脱したとき、次に古いピアが自分で代表ピアになり、自分を代表ピアとした一覧を出す。
 * 古い一覧は、新しく参加したピアを足すことはあっても、古いピアを欠くことは無い。だから、自分より古いピアが残っているピアは自分を代表ピアと思わない。
 */
class TRUEP2PCORE_API FTrueP2PMembership
{
public:
	/** ピア数の上限。 */
	static constexpr int32 MaxPeers = 12;

	/** 最初の1ピアとして始める。自分のIDは0、シートは0。 */
	void InitializeAsFirst(const FString& LocalAddress, int32 InMaxPlayers);

	/** 代表ピアから自分のIDと一覧を受けて始める。一覧に自分がいなければ BadMessage。 */
	FTrueP2PStatus InitializeAsJoiner(FTrueP2PPeerId InLocalPeerId, const FTrueP2PMemberList& List, int32 InMaxPlayers);

	/** 代表ピアだけが呼ぶ。新しいピアにIDとシートを割り当て、一覧の版を1上げる。満員なら SessionFull。 */
	TTrueP2PResult<FTrueP2PMember> AdmitPeer(const FString& Address);

	/** 代表ピアだけが呼ぶ。参加が済んだフラグを付け、版を1上げる。一覧にいなければ MeshIncomplete。 */
	FTrueP2PStatus CompleteJoin(FTrueP2PPeerId PeerId);

	/** 代表ピアだけが呼ぶ。一覧から外し、版を1上げる。一覧にいないピアは無視する。 */
	FTrueP2PStatus RemovePeers(TConstArrayView<FTrueP2PPeerId> PeerIds);

	/** 届いた一覧を、今より新しければ採る。採ったら真。自分が載っていない一覧は採らず BadMessage。 */
	TTrueP2PResult<bool> ApplyMemberList(const FTrueP2PMemberList& List);

	/**
	 * そのピアが離脱したと知った。離脱したピアは代表ピアを選ぶときに数えない。
	 * そのために自分が代表ピアになったら、離脱したピアを除き自分を代表ピアとした一覧を出して真を返す。
	 */
	bool MarkDeparted(FTrueP2PPeerId PeerId);

	/**
	 * 自分が代表ピアなのに、今の一覧が前の代表ピアの出したものなら、自分を代表ピアとした一覧を出して真を返す。
	 * 一番古いピアが参加の途中のまま残り、そのピアが離脱して自分の順になったときや、届いた一覧で自分の参加が済んだときに起きる。
	 */
	bool TakeOverIfNeeded();

	/** 自分が代表ピアか。参加の途中のピアは、一番古くても代表ピアとして動かない。 */
	bool IsRepresentative() const;

	/** 自分の参加が一度でも済んだか。 */
	bool IsLocalJoined() const { return bLocalJoined; }
	FTrueP2PPeerId GetRepresentative() const;
	FTrueP2PPeerId GetLocalPeerId() const { return LocalPeerId; }
	const FTrueP2PMemberList& GetList() const { return List; }
	bool IsDeparted(FTrueP2PPeerId PeerId) const { return Departed.Contains(PeerId); }

	/** 離脱したと知っているピアを除いたピア。IDの小さい順。 */
	TArray<FTrueP2PPeerId> GetActivePeers() const;

private:
	int32 FindFreeSeat() const;
	void TakeOverAsRepresentative();
	void RememberLocalJoined();

	FTrueP2PMemberList List;
	FTrueP2PPeerId LocalPeerId;
	TSet<FTrueP2PPeerId> Departed;
	int32 MaxPlayers = MaxPeers;
	/** 自分の参加が一度でも済んだか。一覧のフラグより、こちらを正とする。 */
	bool bLocalJoined = false;
};
