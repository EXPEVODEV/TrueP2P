// 全ピアでそろえた時刻の見積もり。
// 全ピアが代表ピアの時計に合わせる。各ピアは代表ピアに時刻を尋ね、往復の時間の半分を引いて代表ピアの時刻を見積もる。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PStatus.h"

/**
 * ローカルの時計と、全ピアでそろえた時刻の差を持つ。時計は自分で読まない。ローカルの時刻は呼ぶ側が渡す。
 *
 * 決まり。
 * - 直近8回のうち、往復の時間が一番短かった回の見積もりを採る。回線の揺れの影響を一番受けていない回だから。
 * - 見積もりが変わっても時刻を飛ばさない。1秒あたり最大5%の速さで新しい見積もりへ寄せる。進む速さは0.95倍から1.05倍の間なので、時刻は戻らない。
 * - 差が1秒を超えたときだけ、その場で合わせる。
 * - 代表ピアになったピアは、その時点の自分の値から続ける。
 */
class TRUEP2PCORE_API FTrueP2PClockSync
{
public:
	/** 見積もりに使う直近の回数。 */
	static constexpr int32 NumSamples = 8;
	/** 1秒あたりに寄せてよい差。 */
	static constexpr double SlewRatePerSecond = 0.05;
	/** これを超える差は、寄せずにその場で合わせる。 */
	static constexpr double JumpThresholdSeconds = 1.0;
	/** 往復の時間のうち、片道とみなす割合。行きと帰りが同じ長さと仮定する。 */
	static constexpr double OneWayShareOfRoundTrip = 0.5;

	/** 自分が基準になる。今の値から続け、以後は尋ねない。最初の代表ピアはローカルの時刻をそのまま使う。 */
	void BecomeReference(double LocalSeconds);

	/** 新しい代表ピアに合わせ直す。今の値から寄せ始める。過去の回は捨てる。 */
	void FollowNewReference(double LocalSeconds);

	/**
	 * 1回の問い合わせの結果を足す。
	 * RequestLocalSeconds は尋ねたローカルの時刻、ReferenceSeconds は代表ピアが答えた時刻、ReplyLocalSeconds は答えを受けたローカルの時刻。
	 * 受けた時刻が尋ねた時刻より前なら、壊れた値として使わず BadMessage を返す。自分が基準のときは WrongState を返す。
	 */
	FTrueP2PStatus AddSample(double RequestLocalSeconds, double ReferenceSeconds, double ReplyLocalSeconds);

	/** ローカルの時刻に対する、全ピアでそろえた時刻。まだ1回も合わせていなければローカルの時刻。 */
	double GetSharedSeconds(double LocalSeconds) const;

	bool IsReference() const { return bReference; }

	/** 1回でも合わせたか、自分が基準か。 */
	bool IsSynchronized() const { return bSynchronized || bReference; }

	/** 今の見積もりの元になった回の往復の時間。まだ無ければ負の値。 */
	double GetBestRoundTripSeconds() const;

private:
	struct FTrueP2PClockSample
	{
		double RoundTripSeconds = 0.0;
		double OffsetSeconds = 0.0;
	};

	double GetOffsetAt(double LocalSeconds) const;
	void AnchorAt(double LocalSeconds);
	const FTrueP2PClockSample* FindBestSample() const;

	TArray<FTrueP2PClockSample, TInlineAllocator<NumSamples>> Samples;
	int32 NextSampleIndex = 0;
	// 寄せ始めた時点の差と、その時点のローカルの時刻。差はここから TargetOffsetSeconds へ寄っていく。
	double AnchorOffsetSeconds = 0.0;
	double AnchorLocalSeconds = 0.0;
	double TargetOffsetSeconds = 0.0;
	bool bSynchronized = false;
	bool bReference = false;
};
