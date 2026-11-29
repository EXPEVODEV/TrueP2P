#include "TrueP2PPeerBeaconHost.h"

#include "Engine/NetConnection.h"
#include "HAL/PlatformTime.h"
#include "Net/DataBunch.h"
#include "Net/DataChannel.h"
#include "TrueP2PLog.h"
#include "TrueP2PSettings.h"

namespace TrueP2P::PeerBeaconHost
{
	/**
	 * ハンドシェイクの後、Beaconの参加を待つ時間。Beaconはハンドシェイクの返事を受けたその場で参加を送るので、往復1回で届く。
	 * 中継を通る遠いピアでも届くよう、往復の数倍を取る。
	 */
	constexpr double JoinWaitSeconds = 3.0;
}

ATrueP2PPeerBeaconHost::ATrueP2PPeerBeaconHost(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 受信の途絶えは、プラグインの監視がPeerTimeoutSecondsで見る。Beaconのタイムアウトはそれより長くし、監視より先に切らない。
	const UTrueP2PSettings* Settings = GetDefault<UTrueP2PSettings>();
	BeaconConnectionInitialTimeout = Settings->JoinTimeoutSeconds;
	BeaconConnectionTimeout = Settings->JoinTimeoutSeconds;
	PrimaryActorTick.bCanEverTick = true;
}

void ATrueP2PPeerBeaconHost::NotifyControlMessage(UNetConnection* Connection, uint8 MessageType, FInBunch& Bunch)
{
	if (MessageType == NMT_Hello && Connection)
	{
		HelloWithoutJoin.Add(Connection, FPlatformTime::Seconds());
	}
	else if (MessageType == NMT_BeaconJoin)
	{
		HelloWithoutJoin.Remove(Connection);
	}
	Super::NotifyControlMessage(Connection, MessageType, Bunch);
}

void ATrueP2PPeerBeaconHost::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = FPlatformTime::Seconds();
	for (auto It = HelloWithoutJoin.CreateIterator(); It; ++It)
	{
		UNetConnection* Connection = It.Key().Get();
		if (!Connection || Connection->GetConnectionState() == USOCK_Closed)
		{
			It.RemoveCurrent();
			continue;
		}
		if (Now < It.Value() + TrueP2P::PeerBeaconHost::JoinWaitSeconds)
		{
			continue;
		}
		// Beaconでない接続が、Client to Clientのリッスンへ来た。モードの違いとして断る。ModeMismatch。
		UE_LOG(LogTrueP2P, Warning, TEXT("A connection said hello without joining. It is not a beacon connection. Refused."));
		FString Message = TEXT("TrueP2P:ModeMismatch");
		FNetControlMessage<NMT_Failure>::Send(Connection, Message);
		Connection->FlushNet(true);
		Connection->Close(ENetCloseResult::PreLoginFailure);
		It.RemoveCurrent();
	}
}
