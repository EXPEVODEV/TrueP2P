// ネットワーク分断したときに、どちらの側が続けるかを決める。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PPeerId.h"

/** 1ピアから見た判断の結果。 */
struct FTrueP2PQuorumDecision
{
	/** 自分が続けるか。偽なら自分は Isolated で外れる。 */
	bool bContinue = false;
	/** 続けるピア。IDの小さい順。自分が続けないときは空。 */
	TArray<FTrueP2PPeerId> Continuing;
	/** 外れるピア。IDの小さい順。自分が続けないときは空。 */
	TArray<FTrueP2PPeerId> Removed;
	/** 続ける側の代表ピア。続けるピアのうち一番古いピア。自分が続けないときは無効なID。 */
	FTrueP2PPeerId Representative;
};

/**
 * 基準は、最後に全ピアで確かめた版のピアの一覧。
 * 1. 各ピアの「見えている集合」から、互いに全ピアが見えている最大のまとまりを求める。大きさが同じなら、古いピアを含む方を採る。
 * 2. 自分がそのまとまりに入っていて、まとまりのピア数が一覧の過半数なら続ける。
 * 3. ちょうど半数のときは、参加が一番古いピアを含む側が続ける。
 * 報告がまだ届いていないピアは、全ピアが見えているとみなす。ネットワーク分断の前は全ピアがつながっていたから。
 * 同じ報告の集まりからは、どのピアも同じまとまりを選ぶ。過半数か、最古参を含む半数は1つしか作れないので、代表ピアが同時に2ピアにならない。
 */
class TRUEP2PCORE_API FTrueP2PQuorum
{
public:
	/** 扱えるピア数の上限。見えている集合を16ビットのビットマスクで持つ。 */
	static constexpr int32 MaxMembers = 16;

	/**
	 * BaseMembers は基準の一覧で、IDの小さい順。Visible は報告したピアごとの、見えているピアの一覧。自分の分も入れる。
	 * Local が BaseMembers にいなければ、続けない判断を返す。
	 */
	static FTrueP2PQuorumDecision Decide(TConstArrayView<FTrueP2PPeerId> BaseMembers, const TMap<FTrueP2PPeerId, TArray<FTrueP2PPeerId>>& Visible, FTrueP2PPeerId Local);

	/**
	 * ビットマスクで、最大のまとまりを求める。SeesMasks[i] は i番のピアが見えているピアのビットマスク。i番は古い順の番号。
	 * 互いに見えているピアの組だけを接続とみなす。
	 */
	static uint16 FindBestClique(TConstArrayView<uint16> SeesMasks);

	/** そのまとまりで、NumMembers ピアのうち LocalIndex 番のピアが続けるか。 */
	static bool ShouldContinue(int32 NumMembers, uint16 Clique, int32 LocalIndex);

	/** 同じ大きさなら、古いピアを含む方を良いとする。A が B より良ければ真。 */
	static bool IsBetterClique(uint16 A, uint16 B);
};
