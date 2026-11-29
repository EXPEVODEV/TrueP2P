#include "TrueP2PClockSync.h"

void FTrueP2PClockSync::BecomeReference(double LocalSeconds)
{
	AnchorAt(LocalSeconds);
	TargetOffsetSeconds = AnchorOffsetSeconds;
	Samples.Reset();
	NextSampleIndex = 0;
	bReference = true;
}

void FTrueP2PClockSync::FollowNewReference(double LocalSeconds)
{
	AnchorAt(LocalSeconds);
	TargetOffsetSeconds = AnchorOffsetSeconds;
	Samples.Reset();
	NextSampleIndex = 0;
	bReference = false;
}

FTrueP2PStatus FTrueP2PClockSync::AddSample(double RequestLocalSeconds, double ReferenceSeconds, double ReplyLocalSeconds)
{
	if (bReference)
	{
		return FTrueP2PError::Make(ETrueP2PError::WrongState, FTrueP2PPeerId(), TEXT("The reference clock does not take samples."));
	}
	if (ReplyLocalSeconds < RequestLocalSeconds)
	{
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, FTrueP2PPeerId(), TEXT("The time reply arrived before the request was sent."));
	}
	FTrueP2PClockSample Sample;
	Sample.RoundTripSeconds = ReplyLocalSeconds - RequestLocalSeconds;
	// 代表ピアが答えた時刻は、往復の真ん中の時点の値とみなす。受けた時点の代表ピアの時刻は、それに片道分を足したもの。
	Sample.OffsetSeconds = ReferenceSeconds + Sample.RoundTripSeconds * OneWayShareOfRoundTrip - ReplyLocalSeconds;
	if (Samples.Num() < NumSamples)
	{
		Samples.Add(Sample);
	}
	else
	{
		Samples[NextSampleIndex] = Sample;
	}
	NextSampleIndex = (NextSampleIndex + 1) % NumSamples;

	const FTrueP2PClockSample* Best = FindBestSample();
	check(Best);
	AnchorAt(ReplyLocalSeconds);
	TargetOffsetSeconds = Best->OffsetSeconds;
	if (!bSynchronized || FMath::Abs(TargetOffsetSeconds - AnchorOffsetSeconds) > JumpThresholdSeconds)
	{
		AnchorOffsetSeconds = TargetOffsetSeconds;
	}
	bSynchronized = true;
	return FTrueP2PStatus::Ok();
}

double FTrueP2PClockSync::GetSharedSeconds(double LocalSeconds) const
{
	return LocalSeconds + GetOffsetAt(LocalSeconds);
}

double FTrueP2PClockSync::GetBestRoundTripSeconds() const
{
	const FTrueP2PClockSample* Best = FindBestSample();
	return Best ? Best->RoundTripSeconds : -1.0;
}

double FTrueP2PClockSync::GetOffsetAt(double LocalSeconds) const
{
	const double ElapsedSeconds = FMath::Max(0.0, LocalSeconds - AnchorLocalSeconds);
	const double MaxStepSeconds = SlewRatePerSecond * ElapsedSeconds;
	const double Remaining = TargetOffsetSeconds - AnchorOffsetSeconds;
	return AnchorOffsetSeconds + FMath::Clamp(Remaining, -MaxStepSeconds, MaxStepSeconds);
}

void FTrueP2PClockSync::AnchorAt(double LocalSeconds)
{
	// ローカルの時刻が前に戻って渡されたときは、前の基点のままにする。差が戻る向きに動かないようにするため。
	const double AnchorSeconds = FMath::Max(LocalSeconds, AnchorLocalSeconds);
	AnchorOffsetSeconds = GetOffsetAt(AnchorSeconds);
	AnchorLocalSeconds = AnchorSeconds;
}

const FTrueP2PClockSync::FTrueP2PClockSample* FTrueP2PClockSync::FindBestSample() const
{
	const FTrueP2PClockSample* Best = nullptr;
	for (const FTrueP2PClockSample& Sample : Samples)
	{
		if (!Best || Sample.RoundTripSeconds < Best->RoundTripSeconds)
		{
			Best = &Sample;
		}
	}
	return Best;
}
