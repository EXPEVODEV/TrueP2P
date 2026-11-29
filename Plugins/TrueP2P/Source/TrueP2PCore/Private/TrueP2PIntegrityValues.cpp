#include "TrueP2PIntegrityValues.h"

#include "Algo/AllOf.h"

void FTrueP2PIntegrityValues::Initialize(FTrueP2PPeerId InLocalPeerId, double InIntervalSeconds)
{
	LocalPeerId = InLocalPeerId;
	IntervalSeconds = InIntervalSeconds;
	CurrentBucket = INDEX_NONE;
	Current.Reset();
	Received.Reset();
}

FTrueP2PStatus FTrueP2PIntegrityValues::Submit(FName Name, int64 Value)
{
	if (Name.IsNone() || Name.GetStringLength() > MaxNameLength)
	{
		return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, LocalPeerId, TEXT("SubmitIntegrityValue needs a name of 1 to 64 characters."));
	}
	if (!Current.Contains(Name) && Current.Num() >= MaxEntriesPerBatch)
	{
		return FTrueP2PError::Make(ETrueP2PError::InvalidArgument, LocalPeerId, FString::Printf(TEXT("At most %d names per interval."), MaxEntriesPerBatch));
	}
	Current.Add(Name, Value);
	return FTrueP2PStatus::Ok();
}

TOptional<FTrueP2PIntegrityValueBatch> FTrueP2PIntegrityValues::Advance(double SharedSeconds)
{
	const int64 Bucket = FMath::FloorToInt64(SharedSeconds / IntervalSeconds);
	if (CurrentBucket == INDEX_NONE)
	{
		CurrentBucket = Bucket;
		return TOptional<FTrueP2PIntegrityValueBatch>();
	}
	if (Bucket < CurrentBucket - 1)
	{
		// 共有の時刻が戻る向きに大きく飛んだ。代表ピアが替わった直後などの合わせ直し。古い区切りの値は捨て、新しい区切りから数え直す。
		CurrentBucket = Bucket;
		Current.Reset();
		Received.Reset();
		return TOptional<FTrueP2PIntegrityValueBatch>();
	}
	if (Bucket <= CurrentBucket)
	{
		return TOptional<FTrueP2PIntegrityValueBatch>();
	}
	FTrueP2PIntegrityValueBatch Batch;
	Batch.Bucket = CurrentBucket;
	for (const TPair<FName, int64>& Pair : Current)
	{
		Batch.Entries.Add({ Pair.Key, Pair.Value });
	}
	Received.FindOrAdd(CurrentBucket).Add(LocalPeerId, Current);
	Current.Reset();
	CurrentBucket = Bucket;
	return Batch;
}

FTrueP2PStatus FTrueP2PIntegrityValues::ReceiveBatch(FTrueP2PPeerId From, const FTrueP2PIntegrityValueBatch& Batch)
{
	// 時計のずれで、相手のピアが1つ先の区切りに入っていることがある。古すぎる区切りは比べ終えているので断る。
	const bool bBucketInRange = CurrentBucket == INDEX_NONE || (Batch.Bucket <= CurrentBucket + 1 && Batch.Bucket > CurrentBucket - WaitBuckets * 2);
	if (From == LocalPeerId || Batch.Entries.Num() > MaxEntriesPerBatch || !bBucketInRange)
	{
		return FTrueP2PError::Make(ETrueP2PError::BadMessage, From, TEXT("IntegrityValues"));
	}
	TMap<FName, int64> Values;
	for (const FTrueP2PIntegrityValueEntry& Entry : Batch.Entries)
	{
		if (Entry.Name.IsNone() || Entry.Name.GetStringLength() > MaxNameLength)
		{
			return FTrueP2PError::Make(ETrueP2PError::BadMessage, From, TEXT("IntegrityValues name"));
		}
		Values.Add(Entry.Name, Entry.Value);
	}
	Received.FindOrAdd(Batch.Bucket).Add(From, MoveTemp(Values));
	return FTrueP2PStatus::Ok();
}

TArray<FTrueP2PIntegrityValueVerdict> FTrueP2PIntegrityValues::Compare(TConstArrayView<FTrueP2PPeerId> Participants)
{
	TArray<FTrueP2PIntegrityValueVerdict> Verdicts;
	for (auto It = Received.CreateIterator(); It; ++It)
	{
		const bool bComplete = Algo::AllOf(Participants, [&It](FTrueP2PPeerId PeerId) { return It.Value().Contains(PeerId); });
		const bool bExpired = CurrentBucket != INDEX_NONE && It.Key() + WaitBuckets <= CurrentBucket;
		if (bComplete || bExpired)
		{
			Verdicts.Append(CompareBucket(It.Value()));
			It.RemoveCurrent();
		}
	}
	return Verdicts;
}

void FTrueP2PIntegrityValues::RemovePeer(FTrueP2PPeerId PeerId)
{
	for (TPair<int64, FTrueP2PBucketValues>& Bucket : Received)
	{
		Bucket.Value.Remove(PeerId);
	}
}

TArray<FTrueP2PIntegrityValueVerdict> FTrueP2PIntegrityValues::CompareBucket(const FTrueP2PBucketValues& Values) const
{
	TArray<FTrueP2PIntegrityValueVerdict> Verdicts;
	const TMap<FName, int64>* Mine = Values.Find(LocalPeerId);
	if (!Mine)
	{
		// 自分が出していない区切りでは、自分は多数の側にいない。何も数えない。
		return Verdicts;
	}
	for (const TPair<FName, int64>& Pair : *Mine)
	{
		Verdicts.Append(CompareName(Pair.Key, Values));
	}
	return Verdicts;
}

TArray<FTrueP2PIntegrityValueVerdict> FTrueP2PIntegrityValues::CompareName(FName Name, const FTrueP2PBucketValues& Values) const
{
	TArray<FTrueP2PIntegrityValueVerdict> Verdicts;
	TMap<int64, int32> Tally;
	int32 Submitters = 0;
	for (const TPair<FTrueP2PPeerId, TMap<FName, int64>>& Peer : Values)
	{
		if (const int64* Value = Peer.Value.Find(Name))
		{
			Tally.FindOrAdd(*Value) += 1;
			Submitters += 1;
		}
	}
	const int64 MyValue = Values.FindChecked(LocalPeerId).FindChecked(Name);
	// 自分の値が過半数のときだけ、多数の側として数える。
	if (Submitters < MinSubmitters || Tally.FindChecked(MyValue) * 2 <= Submitters)
	{
		return Verdicts;
	}
	for (const TPair<FTrueP2PPeerId, TMap<FName, int64>>& Peer : Values)
	{
		const int64* Value = Peer.Value.Find(Name);
		if (Value && Peer.Key != LocalPeerId)
		{
			Verdicts.Add({ Peer.Key, Name, *Value != MyValue });
		}
	}
	return Verdicts;
}
