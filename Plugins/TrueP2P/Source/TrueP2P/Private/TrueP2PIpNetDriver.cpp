#include "TrueP2PIpNetDriver.h"

#include "HAL/PlatformTime.h"
#include "TrueP2PIpConnection.h"
#include "TrueP2PNetDriverHooks.h"

bool UTrueP2PIpNetDriver::InitBase(bool bInitAsClient, FNetworkNotify* InNotify, const FURL& URL, bool bReuseAddressAndPort, FString& Error)
{
	// リッスンは、頼んだポートだけで開く。次のポートを試すのはプラグインが行い、16回で止める。
	// 標準は使われていたら512個先まで黙って進む。IpNetDriver.cppのUIpNetDriver::CreateAndBindSocket。
	MaxPortCountToTry = 0;
	// 接続ごとに順番に回すスロットリングを止める。スロットリングがあると、まだチャネルの無い接続へ新しく届くはずのActorが、別の接続の番とだけ重なり続けて何秒も届かない。
	bTickingThrottleEnabled = false;
	if (!Super::InitBase(bInitAsClient, InNotify, URL, bReuseAddressAndPort, Error))
	{
		return false;
	}
	// 受信中の接続を覚える接続にする。接続はこの後で作られる。
	NetConnectionClass = UTrueP2PIpConnection::StaticClass();
	return true;
}

void UTrueP2PIpNetDriver::TickDispatch(float DeltaTime)
{
	// 受信と、その中のRPCの実行。プラグインの負荷として数える。
	const double Start = FPlatformTime::Seconds();
	Super::TickDispatch(DeltaTime);
	FTrueP2PNetDriverHooks::AddCost(FPlatformTime::Seconds() - Start);
}

void UTrueP2PIpNetDriver::TickFlush(float DeltaSeconds)
{
	// 複製と送信。プラグインの負荷として数える。
	const double Start = FPlatformTime::Seconds();
	Super::TickFlush(DeltaSeconds);
	FTrueP2PNetDriverHooks::AddCost(FPlatformTime::Seconds() - Start);
}

void UTrueP2PIpNetDriver::NotifyActorChannelOpen(UActorChannel* Channel, AActor* Actor)
{
	Super::NotifyActorChannelOpen(Channel, Actor);
	FTrueP2PNetDriverHooks::NotifyActorChannelOpen(this, Channel, Actor);
}

void UTrueP2PIpNetDriver::ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject)
{
	if (FTrueP2PNetDriverHooks::ShouldSendToServerConnection(this, Actor, Function))
	{
		InternalProcessRemoteFunction(Actor, SubObject, ServerConnection, Function, Parameters, OutParms, Stack, false);
		return;
	}
	Super::ProcessRemoteFunction(Actor, Function, Parameters, OutParms, Stack, SubObject);
}

bool UTrueP2PIpNetDriver::ShouldCallRemoteFunction(UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags) const
{
	const TOptional<bool> Decision = FTrueP2PNetDriverHooks::ShouldCallRemoteFunction(this, Object, Function, RepFlags);
	return Decision.IsSet() ? Decision.GetValue() : Super::ShouldCallRemoteFunction(Object, Function, RepFlags);
}

bool UTrueP2PIpNetDriver::ShouldClientDestroyActor(AActor* Actor, EChannelCloseReason CloseReason) const
{
	const TOptional<bool> Decision = FTrueP2PNetDriverHooks::ShouldClientDestroyActor(this, Actor, CloseReason);
	return Decision.IsSet() ? Decision.GetValue() : Super::ShouldClientDestroyActor(Actor, CloseReason);
}
