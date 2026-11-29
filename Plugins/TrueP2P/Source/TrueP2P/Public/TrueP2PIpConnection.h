// IPのNetDriverの接続。受けたパケットを処理している間だけ、自分を「受信中の接続」として覚える。
#pragma once

#include "CoreMinimal.h"
#include "IpConnection.h"
#include "TrueP2PIpConnection.generated.h"

UCLASS(transient, config = Engine)
class TRUEP2P_API UTrueP2PIpConnection : public UIpConnection
{
	GENERATED_BODY()

public:
	UTrueP2PIpConnection(const FObjectInitializer& ObjectInitializer);

	/** 接続先が数字のIPアドレスなら、名前解決を待たずに最初のハンドシェイクを出す。 */
	virtual void InitLocalConnection(UNetDriver* InDriver, FSocket* InSocket, const FURL& InURL, EConnectionState InState, int32 InMaxPacket = 0, int32 InPacketOverhead = 0) override;

	virtual void ReceivedRawPacket(void* Data, int32 Count) override;
};
