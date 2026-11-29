// EOSのコネクター用のNetDriver。オーバーライドの中身はFTrueP2PNetDriverHooksにある。
#pragma once

#include "CoreMinimal.h"
#include "NetDriverEOS.h"
#include "TrueP2PEOSNetDriver.generated.h"

/**
 * EOSのNetDriverは、接続のクラスを非公開のUNetConnectionEOSの派生に限る。NetDriverEOS.cppのInitConnect。
 * そのため、受信中の接続を覚える接続の派生クラスを作れず、GetRpcSenderは今は使えない。
 */
UCLASS(transient, config = Engine)
class TRUEP2PEOS_API UTrueP2PEOSNetDriver : public UNetDriverEOS
{
	GENERATED_BODY()

public:
	UTrueP2PEOSNetDriver(const FObjectInitializer& ObjectInitializer);

	virtual void NotifyActorChannelOpen(UActorChannel* Channel, AActor* Actor) override;
	virtual void ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject = nullptr) override;
	virtual bool ShouldCallRemoteFunction(UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags) const override;
	virtual bool ShouldClientDestroyActor(AActor* Actor, EChannelCloseReason CloseReason) const override;
};
