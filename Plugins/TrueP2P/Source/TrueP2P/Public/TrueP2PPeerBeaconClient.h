// 接続1本のBeacon。プラグインの制御メッセージを運び、関連性のビュー位置を持つ。
#pragma once

#include "CoreMinimal.h"
#include "OnlineBeaconClient.h"
#include "TrueP2PPeerId.h"
#include "TrueP2PPeerBeaconClient.generated.h"

/**
 * 接続する側では自分で作り、リッスン側ではエンジンが接続ごとに作る。
 * リッスン側のインスタンスは、その接続のビュー位置になる。相手のピアが通知したビュー位置へ動かす。
 */
UCLASS(transient, notplaceable)
class TRUEP2P_API ATrueP2PPeerBeaconClient : public AOnlineBeaconClient
{
	GENERATED_BODY()

public:
	ATrueP2PPeerBeaconClient(const FObjectInitializer& ObjectInitializer);

	virtual void OnConnected() override;
	virtual void OnFailure() override;

	/** 開く前に、使うNetDriverの定義名を決める。 */
	void SetDefinitionName(FName DefinitionName) { NetDriverDefinitionName = DefinitionName; }

	/** 制御のメッセージを相手のピアへ送る。接続する側とリッスン側のどちらでも呼べる。 */
	void SendControl(const TArray<uint8>& Bytes);

	/** プラグインが振る接続の番号。 */
	int32 LinkId = INDEX_NONE;

	/** つなぐ側で、接続を頼んだときの番号。 */
	int32 ConnectId = INDEX_NONE;

	/** リッスン側で、エンジンが接続ごとに作ったインスタンスか。 */
	bool bHostSide = false;

	/** 相手のピアのID。ハンドシェイクの後で決まる。 */
	FTrueP2PPeerId PeerId;

	/** 接続する側からリッスン側へ。 */
	UFUNCTION(Server, Reliable)
	void ServerControl(const TArray<uint8>& Bytes);

	/** リッスン側から接続する側へ。 */
	UFUNCTION(Client, Reliable)
	void ClientControl(const TArray<uint8>& Bytes);

	/** 接続する側から、自分のビュー位置を通知する。毎秒数回。信頼性は要らない。 */
	UFUNCTION(Server, Unreliable)
	void ServerViewLocation(FVector Location);
};
