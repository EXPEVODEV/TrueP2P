// 違反の検知とキック。
// 「この値はあり得ない」の判定はゲームが行う。数えること、照会、多数決、キックはこの部品が行う。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PIntegrityMessages.h"
#include "TrueP2PResult.h"

/**
 * 1ピアの、違反の数えと照会の状態。通信も時計も持たない。届いたものと今の時刻を受け、送るものと決まったことを返す。
 *
 * 決まり。
 * - 相手のピアと種類の組ごとに連続の回数を数える。ReportValid で0に戻す。猶予の間は数えない。
 * - しきい値に達したら、疑われたピアを除く全ピアへ照会する。同じ相手のピアと種類の照会は、間隔を空けないと始めない。
 * - 照会を受けたピアは、自分の回数がしきい値に達しているかを、疑われたピアを除く全ピアへ送る。
 * - 票は疑われたピアを除くピア。始めたピアは賛成。答えを集める時間のうちに答えなかったピアは反対。
 * - 賛成が過半数なら違反と決まる。全ピアが同じ答えを数えるので、同じ結論になる。
 * - 支持されなかった照会を始めたピアについて、他の全ピアが FalseAccusation を1回数える。
 * - ピア数が2のときは、しきい値に達した時点でセッションを終える。
 */
class TRUEP2PCORE_API FTrueP2PIntegrity
{
public:
	/** 偽の申告を数えるときの種類の名前。 */
	static const FName FalseAccusationKind;

	/**
	 * 受ける側が同じ照会を断る間隔の、決まった間隔に対する割合。
	 * 届くまでの時間は回ごとに違うので、決まった間隔ちょうどで断ると、正しく間隔を空けた照会まで断ることがある。
	 */
	static constexpr double ReceiverIntervalShare = 0.5;

	void Initialize(FTrueP2PPeerId InLocalPeerId, double NowSeconds, const FTrueP2PIntegrityConfig& InConfig);

	/** ピアを足す。猶予は JoinedAtSeconds から数える。 */
	void AddPeer(FTrueP2PPeerId PeerId, double JoinedAtSeconds);

	/** ピアを除く。そのピアについての回数と、そのピアを疑う照会を捨てる。 */
	void RemovePeer(FTrueP2PPeerId PeerId);

	/** ゲームの検算で、そのピアから受けた値があり得なかった。 */
	FTrueP2PIntegrityOutput ReportViolation(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds);

	/** ゲームの検算で、そのピアから受けた値があり得た。回数を0に戻す。 */
	void ReportValid(FTrueP2PPeerId PeerId, FName Kind);

	/** 照会を受けた。From は接続から引いた送り主。 */
	FTrueP2PIntegrityOutput ReceiveInquiry(FTrueP2PPeerId From, const FTrueP2PIntegrityInquiry& Inquiry, double NowSeconds);

	/** 答えを受けた。From は接続から引いた送り主。 */
	FTrueP2PIntegrityOutput ReceiveAnswer(FTrueP2PPeerId From, const FTrueP2PIntegrityAnswer& Answer, double NowSeconds);

	/** 自分へのキックの知らせを受けた。過半数から届いたら Kicked。2ピアのときの知らせなら EndMatch。 */
	TTrueP2PResult<ETrueP2PIntegrityKickResult> ReceiveKick(FTrueP2PPeerId From, const FTrueP2PIntegrityKick& Kick);

	/** 答えを集める時間が過ぎた照会を決める。 */
	FTrueP2PIntegrityOutput Tick(double NowSeconds);

	/**
	 * そのピアを疑う照会のうち、今の答えで過半数に達したものを決め、キックの決定だけを返す。照会は捨てる。
	 * 代表ピアが先にそのピアを一覧から外したとき、自分の決まりかけたキックを落とさないために使う。
	 */
	TArray<FTrueP2PIntegrityKick> DecideKicksAbout(FTrueP2PPeerId Suspect);

	/** そのピアと種類の今の回数。 */
	int32 GetCount(FTrueP2PPeerId PeerId, FName Kind) const;

	/** 自分を含むピアの数。 */
	int32 GetNumParticipants() const { return Peers.Num() + 1; }

private:
	struct FTrueP2PPendingInquiry
	{
		FTrueP2PIntegrityInquiry Inquiry;
		double StartedAtSeconds = 0.0;
		TMap<FTrueP2PPeerId, bool> Answers;
		/** 照会を知った時点の票の数。疑われたピアを除くピア。 */
		int32 NumVoters = 0;
	};

	using FTrueP2PCountKey = TPair<FTrueP2PPeerId, FName>;
	using FTrueP2PInquiryKey = TPair<FTrueP2PPeerId, uint32>;

	bool IsInGrace(FTrueP2PPeerId PeerId, double NowSeconds) const;
	FTrueP2PIntegrityOutput AddCount(FTrueP2PPeerId PeerId, FName Kind, double NowSeconds);
	FTrueP2PIntegrityOutput StartInquiry(FTrueP2PPeerId Suspect, FName Kind, double NowSeconds);
	FTrueP2PIntegrityOutput JoinInquiry(const FTrueP2PIntegrityInquiry& Inquiry, double NowSeconds);
	FTrueP2PIntegrityOutput DecideInquiry(const FTrueP2PPendingInquiry& Pending, double NowSeconds);
	int32 CountYes(const FTrueP2PPendingInquiry& Pending) const;
	void UndoRejectionsAbout(FTrueP2PPeerId Suspect);
	bool IsRateLimited(FTrueP2PPeerId Initiator, FTrueP2PPeerId Suspect, FName Kind, double NowSeconds, double IntervalSeconds) const;
	FString MakeRateKey(FTrueP2PPeerId Initiator, FTrueP2PPeerId Suspect, FName Kind) const;

	FTrueP2PIntegrityConfig Config;
	FTrueP2PPeerId LocalPeerId;
	double LocalJoinedAtSeconds = 0.0;
	TMap<FTrueP2PPeerId, double> Peers;
	TMap<FTrueP2PCountKey, int32> Counts;
	TMap<FTrueP2PInquiryKey, FTrueP2PPendingInquiry> Pending;
	TMap<FString, double> LastInquiryAtSeconds;
	TSet<FTrueP2PPeerId> Kickers;
	/** 支持されなかった照会で数えた FalseAccusation の内訳。疑われたピアごとに、始めたピアと回数。 */
	TMap<FTrueP2PPeerId, TMap<FTrueP2PPeerId, int32>> RejectedAgainst;
	uint32 NextInquiryNumber = 1;
};
