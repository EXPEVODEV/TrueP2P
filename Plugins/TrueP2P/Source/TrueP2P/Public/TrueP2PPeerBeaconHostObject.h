// リッスンに登録するBeaconHostObject。入ってきた接続ごとにBeaconのActorを作り、プラグインへ通知する。
#pragma once

#include "CoreMinimal.h"
#include "OnlineBeaconHostObject.h"
#include "TrueP2PPeerBeaconHostObject.generated.h"

UCLASS(transient, notplaceable)
class TRUEP2P_API ATrueP2PPeerBeaconHostObject : public AOnlineBeaconHostObject
{
	GENERATED_BODY()

public:
	ATrueP2PPeerBeaconHostObject(const FObjectInitializer& ObjectInitializer);

	virtual void OnClientConnected(AOnlineBeaconClient* NewClientActor, UNetConnection* ClientConnection) override;
	virtual void NotifyClientDisconnected(AOnlineBeaconClient* LeavingClientActor) override;
};
