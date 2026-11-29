#include "TrueP2PLedger.h"

AActor* FTrueP2PLedger::FindByGuid(FTrueP2PPeerId OwnerPeerId, uint64 OwnerNetGuid) const
{
	for (const TPair<TWeakObjectPtr<AActor>, FTrueP2PLedgerEntry>& Pair : Entries)
	{
		if (Pair.Key.IsValid() && Pair.Value.OwnerPeerId == OwnerPeerId && Pair.Value.OwnerNetGuid == OwnerNetGuid)
		{
			return Pair.Key.Get();
		}
	}
	return nullptr;
}

TArray<AActor*> FTrueP2PLedger::GetActorsOf(FTrueP2PPeerId OwnerPeerId) const
{
	TArray<AActor*> Actors;
	for (const TPair<TWeakObjectPtr<AActor>, FTrueP2PLedgerEntry>& Pair : Entries)
	{
		if (Pair.Key.IsValid() && Pair.Value.OwnerPeerId == OwnerPeerId)
		{
			Actors.Add(Pair.Key.Get());
		}
	}
	return Actors;
}

TArray<FTrueP2PPeerId> FTrueP2PLedger::GetOwners() const
{
	TArray<FTrueP2PPeerId> Owners;
	for (const TPair<TWeakObjectPtr<AActor>, FTrueP2PLedgerEntry>& Pair : Entries)
	{
		Owners.AddUnique(Pair.Value.OwnerPeerId);
	}
	return Owners;
}

void FTrueP2PLedger::RemoveStale()
{
	for (auto It = Entries.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}
