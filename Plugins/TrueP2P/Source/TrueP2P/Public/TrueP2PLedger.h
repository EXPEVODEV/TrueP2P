// Ledger。どのActorがどのピアのものか。
// オーナーのピアのIDと、オーナー側のNetGUIDの組が、全ピアで同じActorを指す名前になる。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TrueP2PPeerId.h"

/** Ledgerの1行。 */
struct FTrueP2PLedgerEntry
{
	FTrueP2PPeerId OwnerPeerId;
	/** オーナー側のNetGUID。レプリカを受けたチャネルのActorNetGUID。自分のActorでは0。 */
	uint64 OwnerNetGuid = 0;
	/** 代表ピアのActor。GameStateとマップに置いたActor。 */
	bool bShared = false;
};

/** ローカルにある、他のピアのActorのレプリカのLedger。自分のActorは載せない。 */
class TRUEP2P_API FTrueP2PLedger
{
public:
	void Add(AActor* Actor, const FTrueP2PLedgerEntry& Entry) { Entries.Add(Actor, Entry); }
	void Remove(const AActor* Actor) { Entries.Remove(Actor); }
	void Reset() { Entries.Reset(); }
	int32 Num() const { return Entries.Num(); }

	const FTrueP2PLedgerEntry* Find(const AActor* Actor) const { return Entries.Find(Actor); }
	FTrueP2PLedgerEntry* Find(const AActor* Actor) { return Entries.Find(Actor); }

	/** そのオーナー側のNetGUIDを持つレプリカ。 */
	AActor* FindByGuid(FTrueP2PPeerId OwnerPeerId, uint64 OwnerNetGuid) const;

	/** そのピアのActorのレプリカ。破棄済みは除く。 */
	TArray<AActor*> GetActorsOf(FTrueP2PPeerId OwnerPeerId) const;

	/** Ledgerに載っているオーナー。重なりなし。 */
	TArray<FTrueP2PPeerId> GetOwners() const;

	/** 破棄されたレプリカをLedgerから除く。 */
	void RemoveStale();

private:
	TMap<TWeakObjectPtr<AActor>, FTrueP2PLedgerEntry> Entries;
};
