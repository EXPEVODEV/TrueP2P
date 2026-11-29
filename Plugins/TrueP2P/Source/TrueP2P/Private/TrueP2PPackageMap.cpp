#include "TrueP2PPackageMap.h"

#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "TrueP2PLog.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::PackageMap
{
	static UTrueP2PSubsystem* FindSubsystem(const UNetConnection* Connection)
	{
		const UNetDriver* Driver = Connection ? Connection->Driver.Get() : nullptr;
		const UWorld* World = Driver ? Driver->GetWorld() : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	}

	static bool IsExpectedClass(const UObject* Object, const UClass* Class)
	{
		// 標準と同じ型の確かめ。PackageMapClient.cppのSerializeObject。
		return !Class || (Class->HasAnyClassFlags(CLASS_Interface) ? Object->GetClass()->ImplementsInterface(Class) : Object->IsA(Class));
	}
}

bool UTrueP2PPackageMap::SerializeObject(FArchive& Ar, UClass* InClass, UObject*& Obj, FNetworkGUID* OutNetGUID)
{
	// 破棄中のActorは、フラグを書く前に空の参照として書く。標準の書き方は破棄中のActorを見ると、空の参照でこの関数をもう一度呼ぶ。
	// フラグを書いた後に呼び直されるとフラグが2つ並び、読む側は1つしか読まないので、続きの値が1ビットずれる。
	// 参照先のActorが破棄された後、その参照を持つプロパティを複製するときに起き、読む側がInvalid property terminator handleで接続を切る。
	if (Ar.IsSaving() && Obj && !IsValid(Obj))
	{
		UObject* NullObj = nullptr;
		return SerializeObject(Ar, InClass, NullObj, OutNetGUID);
	}
	const UTrueP2PSubsystem* Subsystem = TrueP2P::PackageMap::FindSubsystem(Connection);
	FTrueP2PPeerId Owner;
	FNetworkGUID OwnerGuid;
	uint8 bGlobal = 0;
	if (Ar.IsSaving())
	{
		bGlobal = Subsystem && Subsystem->FindGlobalReference(Obj, Connection->Driver, Owner, OwnerGuid) ? 1 : 0;
	}
	Ar.SerializeBits(&bGlobal, 1);
	if (!bGlobal || Ar.IsError())
	{
		return Super::SerializeObject(Ar, InClass, Obj, OutNetGUID);
	}
	uint32 OwnerValue = Ar.IsSaving() ? static_cast<uint32>(Owner.Value) : 0;
	Ar.SerializeIntPacked(OwnerValue);
	Ar << OwnerGuid;
	// この接続のNetDriverの番号ではないので、呼んだ側へは返さない。
	if (OutNetGUID)
	{
		*OutNetGUID = FNetworkGUID();
	}
	if (Ar.IsSaving() || Ar.IsError())
	{
		return true;
	}
	Owner.Value = static_cast<int32>(OwnerValue);
	Obj = Subsystem ? Subsystem->ResolveGlobalReference(Owner, OwnerGuid) : nullptr;
	if (Obj && !TrueP2P::PackageMap::IsExpectedClass(Obj, InClass))
	{
		Obj = nullptr;
	}
	if (!Obj)
	{
		// まだ届いていないActor。後から引き直す仕組みは持たない。
		UE_LOG(LogTrueP2P, Verbose, TEXT("TRUEP2P_REFERENCE_UNRESOLVED owner=%d guid=%s"), Owner.Value, *OwnerGuid.ToString());
	}
	return Obj != nullptr || !OwnerGuid.IsValid();
}

bool UTrueP2PPackageMap::WriteObject(FArchive& Ar, UObject* InOuter, FNetworkGUID NetGUID, FString ObjName)
{
	uint8 bGlobal = 0;
	Ar.SerializeBits(&bGlobal, 1);
	return Super::WriteObject(Ar, InOuter, NetGUID, ObjName);
}
