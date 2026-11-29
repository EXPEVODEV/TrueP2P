// レイテンシの統計。測るものと相手のピアごとの、件数、中央値、95%の値、最大値。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PLatencyStats.generated.h"

/** 統計の要約。件数が0のときは、値の欄は意味を持たず0のまま。 */
USTRUCT(BlueprintType)
struct TRUEP2PCORE_API FTrueP2PLatencySummary
{
	GENERATED_BODY()

	/** 値の数。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Number of samples."))
	int32 Count = 0;

	/** 中央値。ミリ秒。数が偶数のときは真ん中の2つの平均。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Median in milliseconds."))
	double MedianMs = 0.0;

	/** 95%の値。ミリ秒。小さい順に並べて、件数の95%の位置を切り上げた順位の値。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "95th percentile in milliseconds, nearest rank."))
	double P95Ms = 0.0;

	/** 最大値。ミリ秒。 */
	UPROPERTY(BlueprintReadOnly, Category = "TrueP2P", meta = (ToolTip = "Maximum in milliseconds."))
	double MaxMs = 0.0;

	bool HasValues() const { return Count > 0; }
};

/** 値をためて要約を作る。ためた値は要約を作っても消えない。 */
class TRUEP2PCORE_API FTrueP2PLatencyStats
{
public:
	/** 95%の値の位置。 */
	static constexpr double Percentile95 = 0.95;

	void Add(double ValueMs) { Values.Add(ValueMs); }

	void Reset() { Values.Reset(); }

	int32 Num() const { return Values.Num(); }

	/** 要約を作る。値が無ければ件数0の要約。 */
	FTrueP2PLatencySummary Summarize() const;

	/** 並べた値から要約を作る。並べてあることを呼ぶ側が守る。 */
	static FTrueP2PLatencySummary SummarizeSorted(TConstArrayView<double> SortedValues);

private:
	TArray<double> Values;
};
