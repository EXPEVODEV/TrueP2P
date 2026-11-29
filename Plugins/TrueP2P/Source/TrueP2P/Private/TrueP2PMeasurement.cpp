#include "TrueP2PMeasurement.h"

#include "Misc/App.h"
#include "TrueP2PLatencyProbe.h"
#include "Misc/FileHelper.h"

FTrueP2PMeasurement::FTrueP2PMeasurement(uint32 InRunId, double InEndAtSeconds, int32 InLocalPeer, FString InFilePath, TArray<FString> HeaderLines, TFunction<double(double)> InSharedClock)
	: RunId(InRunId)
	, EndAtSeconds(InEndAtSeconds)
	, LocalPeer(InLocalPeer)
	, FilePath(MoveTemp(InFilePath))
	, SharedClock(MoveTemp(InSharedClock))
	, Lines(MoveTemp(HeaderLines))
{
	// 先頭に条件を書き、その後に列の名前。
	Lines.Add(TEXT("local_seconds,shared_seconds,metric,peer,value,frame_ms"));
}

ATrueP2PLatencyProbe* FTrueP2PMeasurement::GetProbe() const
{
	return Probe.Get();
}

void FTrueP2PMeasurement::SetProbe(ATrueP2PLatencyProbe* InProbe)
{
	Probe = InProbe;
}

void FTrueP2PMeasurement::MarkPingSent(int32 InSequence, int32 Peer, double NowSeconds)
{
	PingSentAt.Add(TPair<int32, int32>(InSequence, Peer), NowSeconds);
}

void FTrueP2PMeasurement::HandlePingReturned(int32 InSequence, int32 Peer, float HoldMs, double NowSeconds)
{
	double SentAt = 0.0;
	if (PingSentAt.RemoveAndCopyValue(TPair<int32, int32>(InSequence, Peer), SentAt))
	{
		const double RoundTripMs = (NowSeconds - SentAt) * 1000.0;
		Record(TEXT("M1"), Peer, FMath::Max(0.0, (RoundTripMs - HoldMs) * 0.5), NowSeconds);
	}
}

void FTrueP2PMeasurement::MarkBumpSent(int32 InSequence, double NowSeconds)
{
	BumpSentAt.Add(InSequence, NowSeconds);
}

void FTrueP2PMeasurement::HandleCounterSeen(int32 InSequence, double NowSeconds)
{
	double SentAt = 0.0;
	if (BumpSentAt.RemoveAndCopyValue(InSequence, SentAt))
	{
		Record(TEXT("M2"), LocalPeer, (NowSeconds - SentAt) * 1000.0, NowSeconds);
	}
}

void FTrueP2PMeasurement::Record(FName Metric, int32 Peer, double Value, double NowSeconds)
{
	const double FrameMs = FApp::GetDeltaTime() * 1000.0;
	Lines.Add(FString::Printf(TEXT("%.6f,%.6f,%s,%d,%.3f,%.3f"), NowSeconds, SharedClock ? SharedClock(NowSeconds) : NowSeconds, *Metric.ToString(), Peer, Value, FrameMs));
	Stats.FindOrAdd(TPair<FName, int32>(Metric, Peer)).Add(Value);
}

TArray<FTrueP2PMeasurementResult> FTrueP2PMeasurement::Finish()
{
	FFileHelper::SaveStringArrayToFile(Lines, *FilePath);
	TArray<FTrueP2PMeasurementResult> Results;
	for (const TPair<TPair<FName, int32>, FTrueP2PLatencyStats>& Pair : Stats)
	{
		FTrueP2PMeasurementResult& Result = Results.AddDefaulted_GetRef();
		Result.Metric = Pair.Key.Key;
		Result.PeerId = Pair.Key.Value;
		Result.Summary = Pair.Value.Summarize();
	}
	// 読みやすいように、測るもの、相手のピアの順に並べる。
	Results.Sort([](const FTrueP2PMeasurementResult& A, const FTrueP2PMeasurementResult& B)
	{
		return A.Metric != B.Metric ? A.Metric.LexicalLess(B.Metric) : A.PeerId < B.PeerId;
	});
	return Results;
}
