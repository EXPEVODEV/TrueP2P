// Actorへの参照を読み書きするPackageMap。
// Client to Clientでは、他のピアのActorへの参照を、オーナーのピアのIDとオーナー側のNetGUIDの組で送る。
// NetGUIDはNetDriverごとに振られ、送ったNetDriverの番号は、受けたピアの別のNetDriverでは引けないため。
#pragma once

#include "CoreMinimal.h"
#include "Engine/PackageMapClient.h"
#include "TrueP2PPackageMap.generated.h"

UCLASS(transient)
class TRUEP2P_API UTrueP2PPackageMap : public UPackageMapClient
{
	GENERATED_BODY()

public:
	/** 参照の前に1ビットのフラグを置く。真なら、続きはオーナーのIDとオーナー側のNetGUID。偽なら標準の書き方。 */
	virtual bool SerializeObject(FArchive& Ar, UClass* InClass, UObject*& Obj, FNetworkGUID* OutNetGUID = nullptr) override;
	/** 標準の書き方の簡略版。読む側はSerializeObjectで読むので、同じフラグを置く。PackageMapClient.cppのWriteObject。 */
	virtual bool WriteObject(FArchive& Ar, UObject* InOuter, FNetworkGUID NetGUID, FString ObjName) override;
};
