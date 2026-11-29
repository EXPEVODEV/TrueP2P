#include "TrueP2PLatencyStats.h"

FTrueP2PLatencySummary FTrueP2PLatencyStats::Summarize() const
{
	TArray<double> Sorted = Values;
	Sorted.Sort();
	return SummarizeSorted(Sorted);
}

FTrueP2PLatencySummary FTrueP2PLatencyStats::SummarizeSorted(TConstArrayView<double> SortedValues)
{
	FTrueP2PLatencySummary Summary;
	const int32 Count = SortedValues.Num();
	Summary.Count = Count;
	if (Count == 0)
	{
		return Summary;
	}
	const int32 Middle = Count / 2;
	Summary.MedianMs = Count % 2 == 1 ? SortedValues[Middle] : (SortedValues[Middle - 1] + SortedValues[Middle]) / 2.0;
	// 順位は1から数える。件数の95%を切り上げた順位の値を採る。
	const int32 Rank = FMath::Clamp(FMath::CeilToInt32(Percentile95 * Count), 1, Count);
	Summary.P95Ms = SortedValues[Rank - 1];
	Summary.MaxMs = SortedValues[Count - 1];
	return Summary;
}
