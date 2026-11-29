// Actorへの参照。
// オーナーのピアのIDとオーナー側のNetGUIDの組は、全ピアで同じActorを指す。Ledgerと同じ名前の付け方。
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "GameFramework/Actor.h"
#include "TrueP2PPeerBeaconClient.h"
#include "TrueP2PPeerBeaconHost.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::References
{
	static const AActor* FindActor(const UObject* Object)
	{
		const AActor* Actor = Cast<AActor>(Object);
		return Actor ? Actor : Object->GetTypedOuter<AActor>();
	}
}

bool UTrueP2PSubsystem::FindGlobalReference(const UObject* Object, const UNetDriver* SendingDriver, FTrueP2PPeerId& OutOwner, FNetworkGUID& OutGuid) const
{
	// セッションの外では、標準の複製のままで通じる。マップに置いたActorは、名前で引けるので標準のままで通じる。
	if (GetNetMode() != ETrueP2PNetMode::ClientToClient || !IsValid(Object) || !SendingDriver || Object->IsFullNameStableForNetworking())
	{
		return false;
	}
	const AActor* Actor = TrueP2P::References::FindActor(Object);
	const FName HomeName = Actor ? Actor->GetNetDriverName() : NAME_None;
	if (HomeName.IsNone() || HomeName == SendingDriver->NetDriverName)
	{
		return false;
	}
	// Actorが結び付いたNetDriverが、オーナー側。自分のActorなら自分のリッスン、他のピアのActorならそのピアへの接続。
	const UNetDriver* HomeDriver = nullptr;
	if (Host && Host->GetNetDriver() && HomeName == Host->GetNetDriverName())
	{
		HomeDriver = Host->GetNetDriver();
		OutOwner = GetLocalPeerId();
	}
	else if (const FTrueP2PLedgerEntry* Entry = Actor ? Ledger.Find(Actor) : nullptr)
	{
		const ATrueP2PPeerBeaconClient* Beacon = FindOutgoingBeacon(Entry->OwnerPeerId);
		HomeDriver = Beacon && Beacon->GetNetDriver() && Beacon->GetNetDriver()->NetDriverName == HomeName ? Beacon->GetNetDriver() : nullptr;
		OutOwner = Entry->OwnerPeerId;
	}
	OutGuid = HomeDriver && HomeDriver->GuidCache.IsValid() ? HomeDriver->GuidCache->GetNetGUID(Object) : FNetworkGUID();
	return OutOwner.IsValid() && OutGuid.IsValid();
}

UObject* UTrueP2PSubsystem::ResolveGlobalReference(FTrueP2PPeerId Owner, const FNetworkGUID& Guid) const
{
	const UNetDriver* HomeDriver = nullptr;
	if (Owner.IsValid() && Owner == GetLocalPeerId())
	{
		HomeDriver = Host ? Host->GetNetDriver() : nullptr;
	}
	else if (const ATrueP2PPeerBeaconClient* Beacon = FindOutgoingBeacon(Owner))
	{
		HomeDriver = Beacon->GetNetDriver();
	}
	return HomeDriver && HomeDriver->GuidCache.IsValid() && Guid.IsValid() ? HomeDriver->GuidCache->GetObjectFromNetGUID(Guid, false) : nullptr;
}
