#include "TrueP2PPeerBeaconHostObject.h"

#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "TrueP2PPeerBeaconClient.h"
#include "TrueP2PSubsystem.h"

ATrueP2PPeerBeaconHostObject::ATrueP2PPeerBeaconHostObject(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ClientBeaconActorClass = ATrueP2PPeerBeaconClient::StaticClass();
	BeaconTypeName = ClientBeaconActorClass->GetName();
}

void ATrueP2PPeerBeaconHostObject::OnClientConnected(AOnlineBeaconClient* NewClientActor, UNetConnection* ClientConnection)
{
	Super::OnClientConnected(NewClientActor, ClientConnection);
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UTrueP2PSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	ATrueP2PPeerBeaconClient* Beacon = Cast<ATrueP2PPeerBeaconClient>(NewClientActor);
	if (Subsystem && Beacon && ClientConnection)
	{
		Subsystem->HandleIncomingConnected(Beacon, ClientConnection->LowLevelGetRemoteAddress(false));
	}
}

void ATrueP2PPeerBeaconHostObject::NotifyClientDisconnected(AOnlineBeaconClient* LeavingClientActor)
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UTrueP2PSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	if (ATrueP2PPeerBeaconClient* Beacon = Cast<ATrueP2PPeerBeaconClient>(LeavingClientActor); Beacon && Subsystem)
	{
		Subsystem->HandleIncomingClosed(Beacon);
	}
	Super::NotifyClientDisconnected(LeavingClientActor);
}
