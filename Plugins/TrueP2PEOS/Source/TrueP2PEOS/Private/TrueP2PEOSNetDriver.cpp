#include "TrueP2PEOSNetDriver.h"

#include "TrueP2PNetDriverHooks.h"

UTrueP2PEOSNetDriver::UTrueP2PEOSNetDriver(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 接続ごとに順番に回すスロットリングを止める。
	bTickingThrottleEnabled = false;
}

void UTrueP2PEOSNetDriver::NotifyActorChannelOpen(UActorChannel* Channel, AActor* Actor)
{
	Super::NotifyActorChannelOpen(Channel, Actor);
	FTrueP2PNetDriverHooks::NotifyActorChannelOpen(this, Channel, Actor);
}

void UTrueP2PEOSNetDriver::ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject)
{
	if (FTrueP2PNetDriverHooks::ShouldSendToServerConnection(this, Actor, Function))
	{
		InternalProcessRemoteFunction(Actor, SubObject, ServerConnection, Function, Parameters, OutParms, Stack, false);
		return;
	}
	Super::ProcessRemoteFunction(Actor, Function, Parameters, OutParms, Stack, SubObject);
}

bool UTrueP2PEOSNetDriver::ShouldCallRemoteFunction(UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags) const
{
	const TOptional<bool> Decision = FTrueP2PNetDriverHooks::ShouldCallRemoteFunction(this, Object, Function, RepFlags);
	return Decision.IsSet() ? Decision.GetValue() : Super::ShouldCallRemoteFunction(Object, Function, RepFlags);
}

bool UTrueP2PEOSNetDriver::ShouldClientDestroyActor(AActor* Actor, EChannelCloseReason CloseReason) const
{
	const TOptional<bool> Decision = FTrueP2PNetDriverHooks::ShouldClientDestroyActor(this, Actor, CloseReason);
	return Decision.IsSet() ? Decision.GetValue() : Super::ShouldClientDestroyActor(Actor, CloseReason);
}
