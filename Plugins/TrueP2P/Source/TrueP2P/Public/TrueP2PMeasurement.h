// 計測の記録。CSVへ1行ずつためて終わりに書き、測るものと相手のピアごとの要約を作る。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PLatencyStats.h"
#include "TrueP2PMeasurement.generated.h"

class ATrueP2PLatencyProbe;

/** 計測の要約の1行。測るものと相手のピアの組ごと。 */
USTRUCT(BlueprintType)
struct TRUEP2P_API FTrueP2PMeasurementResult
{
	GENERATED_BODY()

	/** 測るもの。M1、M2、M3.Rtt、M3.Jitter、M3.InLoss、M3.OutLoss、M4.InBytes、M4.OutBytes。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Metric name such as M1 or M3.Rtt."))
	FName Metric;

	/** 相手のピアのID。M2は自分。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Peer id of the other side. Own id for M2."))
	int32 PeerId = -1;

	/** 件数、中央値、95%の値、最大値。M1とM2とM3.Rttはミリ秒、損失は割合、M4は毎秒のバイト数。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Count, median, 95th percentile and maximum."))
	FTrueP2PLatencySummary Summary;
};

/** 1回の計測。計測を始めたピアごとに1つ。 */
class TRUEP2P_API FTrueP2PMeasurement
{
public:
	FTrueP2PMeasurement(uint32 InRunId, double InEndAtSeconds, int32 InLocalPeer, FString InFilePath, TArray<FString> HeaderLines, TFunction<double(double)> InSharedClock);

	uint32 GetRunId() const { return RunId; }
	int32 GetLocalPeer() const { return LocalPeer; }
	bool IsOver(double NowSeconds) const { return NowSeconds >= EndAtSeconds; }
	const FString& GetFilePath() const { return FilePath; }

	ATrueP2PLatencyProbe* GetProbe() const;
	void SetProbe(ATrueP2PLatencyProbe* InProbe);
	int32 NextSequence() { return ++Sequence; }

	/** M1。行きを送った時刻を覚える。 */
	void MarkPingSent(int32 Sequence, int32 Peer, double NowSeconds);

	/** M1。返りを受けた。往復から相手のピアの処理の時間を引き、半分にする。 */
	void HandlePingReturned(int32 Sequence, int32 Peer, float HoldMs, double NowSeconds);

	/** M2。依頼を出した時刻を覚える。 */
	void MarkBumpSent(int32 Sequence, double NowSeconds);

	/** M2。自分のローカルで値が変わった。 */
	void HandleCounterSeen(int32 Sequence, double NowSeconds);

	/** 1つの計測を記録する。 */
	void Record(FName Metric, int32 Peer, double Value, double NowSeconds);

	/** 記録をCSVへ書き、要約を返す。 */
	TArray<FTrueP2PMeasurementResult> Finish();

private:
	uint32 RunId = 0;
	double EndAtSeconds = 0.0;
	int32 LocalPeer = -1;
	FString FilePath;
	TFunction<double(double)> SharedClock;
	TWeakObjectPtr<ATrueP2PLatencyProbe> Probe;
	int32 Sequence = 0;
	TArray<FString> Lines;
	TMap<TPair<int32, int32>, double> PingSentAt;
	TMap<int32, double> BumpSentAt;
	TMap<TPair<FName, int32>, FTrueP2PLatencyStats> Stats;
};
