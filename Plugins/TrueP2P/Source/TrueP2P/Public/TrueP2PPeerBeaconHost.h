// リッスン。コネクターのNetDriverの定義名で開く。
#pragma once

#include "CoreMinimal.h"
#include "OnlineBeaconHost.h"
#include "TrueP2PPeerBeaconHost.generated.h"

UCLASS(transient, notplaceable)
class TRUEP2P_API ATrueP2PPeerBeaconHost : public AOnlineBeaconHost
{
	GENERATED_BODY()

public:
	ATrueP2PPeerBeaconHost(const FObjectInitializer& ObjectInitializer);

	/** 開く前に、使うNetDriverの定義名を決める。 */
	void SetDefinitionName(FName DefinitionName) { NetDriverDefinitionName = DefinitionName; }

	/** ハンドシェイクの後にBeaconの参加が続かない接続を覚える。Beaconでない接続を見分けるため。 */
	virtual void NotifyControlMessage(UNetConnection* Connection, uint8 MessageType, FInBunch& Bunch) override;

	virtual void Tick(float DeltaSeconds) override;

private:
	/**
	 * ハンドシェイクを受けて、まだBeaconの参加が来ていない接続と、ハンドシェイクの時刻。
	 * Beaconはハンドシェイクの返事を受けるとすぐ参加を送る。ゲームの接続は送らずに待つので、待ち続ける接続はゲームの接続と分かる。
	 */
	TMap<TWeakObjectPtr<UNetConnection>, double> HelloWithoutJoin;
};
