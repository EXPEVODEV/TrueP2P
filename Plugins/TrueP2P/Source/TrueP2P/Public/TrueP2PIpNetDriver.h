// IPのコネクター用のNetDriver。オーバーライドの中身はFTrueP2PNetDriverHooksにある。
#pragma once

#include "CoreMinimal.h"
#include "IpNetDriver.h"
#include "TrueP2PIpNetDriver.generated.h"

UCLASS(transient, config = Engine)
class TRUEP2P_API UTrueP2PIpNetDriver : public UIpNetDriver
{
	GENERATED_BODY()

public:
	virtual bool InitBase(bool bInitAsClient, FNetworkNotify* InNotify, const FURL& URL, bool bReuseAddressAndPort, FString& Error) override;
	virtual void NotifyActorChannelOpen(UActorChannel* Channel, AActor* Actor) override;
	virtual void TickDispatch(float DeltaTime) override;
	virtual void TickFlush(float DeltaSeconds) override;
	virtual void ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject = nullptr) override;
	virtual bool ShouldCallRemoteFunction(UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags) const override;
	virtual bool ShouldClientDestroyActor(AActor* Actor, EChannelCloseReason CloseReason) const override;
};
