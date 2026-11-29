#include "TrueP2PNetDriverHooks.h"

#include "Engine/ActorChannel.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "OnlineBeaconClient.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::Hooks
{
	// ゲームスレッドだけで使う。受けたパケットの処理は、ゲームスレッドの1つの呼び出しの中で終わる。
	static UNetConnection* ReceivingConnection = nullptr;
	static double CostSeconds = 0.0;

	static UTrueP2PSubsystem* FindSubsystem(const UNetDriver* Driver)
	{
		const UWorld* World = Driver ? Driver->GetWorld() : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	}

	static AActor* FindActor(UObject* Object)
	{
		AActor* Actor = Cast<AActor>(Object);
		return Actor ? Actor : (Object ? Object->GetTypedOuter<AActor>() : nullptr);
	}
}

bool FTrueP2PNetDriverHooks::ShouldSendToServerConnection(const UNetDriver* Driver, const AActor* Actor, const UFunction* Function)
{
	// 標準のProcessRemoteFunctionは所有する接続を探し、他のピアのレプリカには無いので捨てる。NetDriver.cppのUNetDriver::ProcessRemoteFunction。
	const bool bServerFunction = Function && (Function->FunctionFlags & FUNC_NetServer) != 0;
	return bServerFunction && Driver->ServerConnection && Actor && !Actor->GetNetConnection();
}

TOptional<bool> FTrueP2PNetDriverHooks::ShouldCallRemoteFunction(const UNetDriver* Driver, UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags)
{
	// オーナー側では、頼んできた接続はActorを所有していないので、標準では断られる。DataReplication.cppのFObjectReplicator::ReceivedRPC。
	const bool bServerFunction = Function && (Function->FunctionFlags & FUNC_NetServer) != 0;
	const AActor* Actor = TrueP2P::Hooks::FindActor(Object);
	const UTrueP2PSubsystem* Subsystem = TrueP2P::Hooks::FindSubsystem(Driver);
	const bool bPluginActor = Actor && !Actor->IsA<AOnlineBeaconClient>() && Subsystem && Subsystem->IsReplicatedByPlugin(Actor);
	if (Driver->IsServer() && bServerFunction && bPluginActor && !RepFlags.bIgnoreRPCs)
	{
		return true;
	}
	return TOptional<bool>();
}

void FTrueP2PNetDriverHooks::NotifyActorChannelOpen(UNetDriver* Driver, UActorChannel* Channel, AActor* Actor)
{
	// 通知はプロセスの全てのNetDriverへ届く。自分の接続のチャネルだけを扱う。DataChannel.cppのUActorChannel::ProcessBunch。
	const bool bMine = Channel && Channel->Connection && Channel->Connection->Driver == Driver && Driver->ServerConnection == Channel->Connection;
	if (!bMine || !Actor || Actor->IsA<AOnlineBeaconClient>())
	{
		return;
	}
	if (UTrueP2PSubsystem* Subsystem = TrueP2P::Hooks::FindSubsystem(Driver))
	{
		Subsystem->HandleReplicaOpened(Driver, Channel, Actor);
	}
}

TOptional<bool> FTrueP2PNetDriverHooks::ShouldClientDestroyActor(const UNetDriver* Driver, AActor* Actor, EChannelCloseReason CloseReason)
{
	// オーナーがチャネルを閉じたときは、受けたパケットの処理の中で呼ばれる。DataChannel.cppのUChannel::ReceivedRawBunch。
	// 接続の後始末では、理由がDestroyedのまま受信の外で呼ばれる。NetConnection.cppのUNetConnection::CleanUp。
	const UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UTrueP2PSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	if (Subsystem && Subsystem->ShouldKeepReplica(Actor, TrueP2P::Hooks::ReceivingConnection))
	{
		return false;
	}
	return TOptional<bool>();
}

void FTrueP2PNetDriverHooks::BeginReceive(UNetConnection* Connection)
{
	TrueP2P::Hooks::ReceivingConnection = Connection;
}

void FTrueP2PNetDriverHooks::EndReceive(UNetConnection* Previous)
{
	TrueP2P::Hooks::ReceivingConnection = Previous;
}

UNetConnection* FTrueP2PNetDriverHooks::GetReceivingConnection()
{
	return TrueP2P::Hooks::ReceivingConnection;
}

void FTrueP2PNetDriverHooks::AddCost(double Seconds)
{
	TrueP2P::Hooks::CostSeconds += Seconds;
}

double FTrueP2PNetDriverHooks::TakeCost()
{
	const double Taken = TrueP2P::Hooks::CostSeconds;
	TrueP2P::Hooks::CostSeconds = 0.0;
	return Taken;
}
