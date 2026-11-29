#include "TrueP2PSteamNetDriver.h"

#include "Engine/NetConnection.h"
#include "HAL/PlatformTime.h"
#include "Engine/PackageMapClient.h"
#include "TrueP2PNetDriverHooks.h"
#include "TrueP2PPackageMap.h"
#include "TrueP2PSteamConnLog.h"
#include "TrueP2PSteamDiag.h"
#include "TrueP2PSteamStatus.h"
#include "PacketHandler.h"
#include "SocketSubsystem.h"
#include "SteamSocketsSubsystem.h"

namespace TrueP2P::SteamDriver
{
	static const TCHAR* StateName(EConnectionState State)
	{
		switch (State)
		{
		case USOCK_Invalid: return TEXT("invalid");
		case USOCK_Closed: return TEXT("closed");
		case USOCK_Pending: return TEXT("pending");
		case USOCK_Open: return TEXT("open");
		default: return TEXT("unknown");
		}
	}
}

namespace TrueP2P::SteamDriver
{
	/** 宛先に合う、受けた側の接続。古い接続が残っているときは新しいほう。無ければnullptr。 */
	static UNetConnection* FindIncomingFor(const TArray<TObjectPtr<UNetConnection>>& Connections, const TSharedPtr<const FInternetAddr>& Address)
	{
		UNetConnection* Found = nullptr;
		if (!Address.IsValid())
		{
			return nullptr;
		}
		for (const TObjectPtr<UNetConnection>& Connection : Connections)
		{
			if (Connection && Connection->GetConnectionState() != USOCK_Closed && Connection->RemoteAddr.IsValid() && *Connection->RemoteAddr == *Address)
			{
				Found = Connection;
			}
		}
		return Found;
	}

	/** 標準のPackageMapは、まだ何も送受信していないので、捨てて作り直して差し支えない。UNetConnection::InitBaseと同じ手順。 */
	static void ReplacePackageMap(UNetDriver* Driver, UNetConnection* Connection)
	{
		if (!Connection || (Connection->PackageMap && Connection->PackageMap->IsA(UTrueP2PPackageMap::StaticClass())))
		{
			return;
		}
		Connection->PackageMapClass = UTrueP2PPackageMap::StaticClass();
		UPackageMapClient* Map = NewObject<UPackageMapClient>(Connection, UTrueP2PPackageMap::StaticClass());
		Map->Initialize(Connection, Driver->GetNetGuidCache());
		Connection->PackageMap = Map;
		FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=package_map remote=%s"), *Connection->LowLevelGetRemoteAddress(true)));
	}
}

UTrueP2PSteamNetDriver::UTrueP2PSteamNetDriver()
{
	// 接続ごとに順番に回すスロットリングを止める。
	bTickingThrottleEnabled = false;
}

bool UTrueP2PSteamNetDriver::InitConnect(FNetworkNotify* InNotify, const FURL& ConnectURL, FString& Error)
{
	TrueP2P::SteamConnLog::Ensure();
	ConnectStartSeconds = FPlatformTime::Seconds();
	LastServerState = USOCK_Invalid;
	FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=connect_begin host=%s vport=%d %s"), *ConnectURL.Host, ConnectURL.Port, *FTrueP2PSteamStatus::DescribeRelay()));
	const bool bStarted = Super::InitConnect(InNotify, ConnectURL, Error);
	// 最初のパケットを出す前に、PackageMapを取り替える。
	EnsurePackageMaps();
	FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=connect_started ok=%d host=%s vport=%d error=\"%s\""), bStarted ? 1 : 0, *ConnectURL.Host, ConnectURL.Port, *Error));
	return bStarted;
}

bool UTrueP2PSteamNetDriver::InitListen(FNetworkNotify* InNotify, FURL& LocalURL, bool bReuseAddressAndPort, FString& Error)
{
	// 前のLevelで閉じたソケットは、SteamSocketsが次の周期まで消さずに残す。同じ仮想ポートを開く前に、溜まった削除を流す。
	// Levelを移るとき、参加先として広告した仮想ポートと同じ番号で開き直すため。
	TrueP2P::SteamConnLog::Ensure();
	FlushPendingSocketRemovals();
	bool bStarted = Super::InitListen(InNotify, LocalURL, bReuseAddressAndPort, Error);
	if (!bStarted)
	{
		// 削除が間に合わなかったときのため、もう一度流して1回だけやり直す。
		FlushPendingSocketRemovals();
		Error.Reset();
		bStarted = Super::InitListen(InNotify, LocalURL, bReuseAddressAndPort, Error);
		FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=listen_retry ok=%d vport=%d"), bStarted ? 1 : 0, LocalURL.Port));
	}
	ListenVirtualPort = bStarted ? LocalURL.Port : INDEX_NONE;
	FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=listen ok=%d steamid=%llu vport=%d error=\"%s\" %s"), bStarted ? 1 : 0, FTrueP2PSteamStatus::GetLocalSteamId64(), LocalURL.Port, *Error, *FTrueP2PSteamStatus::DescribeRelay()));
	return bStarted;
}

void UTrueP2PSteamNetDriver::TickDispatch(float DeltaTime)
{
	// 受信と、その中のRPCの実行。プラグインの負荷として数える。
	const double Start = FPlatformTime::Seconds();
	// 受信中の接続を覚える。レプリカを残すかの判定は、接続のNetDriverだけを見る。接続が複数あるNetDriverでは、どのピアからか分からないのでnullptrにする。
	UNetConnection* Receiving = ServerConnection ? ToRawPtr(ServerConnection) : (ClientConnections.Num() == 1 ? ToRawPtr(ClientConnections[0]) : nullptr);
	// 新しく受けた接続は、最初のパケットを読む前にPackageMapを取り替える。
	EnsurePackageMaps();
	UNetConnection* Previous = FTrueP2PNetDriverHooks::GetReceivingConnection();
	FTrueP2PNetDriverHooks::BeginReceive(Receiving);
	Super::TickDispatch(DeltaTime);
	FTrueP2PNetDriverHooks::EndReceive(Previous);
	FTrueP2PNetDriverHooks::AddCost(FPlatformTime::Seconds() - Start);
	ReportConnectionChanges();
}

void UTrueP2PSteamNetDriver::TickFlush(float DeltaSeconds)
{
	// 複製と送信。プラグインの負荷として数える。
	const double Start = FPlatformTime::Seconds();
	Super::TickFlush(DeltaSeconds);
	FTrueP2PNetDriverHooks::AddCost(FPlatformTime::Seconds() - Start);
}

void UTrueP2PSteamNetDriver::FlushPendingSocketRemovals()
{
	if (ISocketSubsystem* Sockets = ISocketSubsystem::Get(STEAM_SOCKETS_SUBSYSTEM))
	{
		static_cast<FSteamSocketsSubsystem*>(Sockets)->Tick(0.0f);
	}
}

void UTrueP2PSteamNetDriver::EnsurePackageMaps()
{
	TrueP2P::SteamDriver::ReplacePackageMap(this, ServerConnection);
	for (const TObjectPtr<UNetConnection>& Connection : ClientConnections)
	{
		TrueP2P::SteamDriver::ReplacePackageMap(this, Connection);
	}
}

void UTrueP2PSteamNetDriver::ReportConnectionChanges()
{
	if (ServerConnection)
	{
		const EConnectionState State = ServerConnection->GetConnectionState();
		if (State != LastServerState)
		{
			LastServerState = State;
			FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=connect_state state=%s remote=%s elapsed=%.2f in_packets=%d out_packets=%d"), TrueP2P::SteamDriver::StateName(State), *ServerConnection->LowLevelGetRemoteAddress(true), FPlatformTime::Seconds() - ConnectStartSeconds, ServerConnection->InTotalPackets, ServerConnection->OutTotalPackets));
		}
		return;
	}
	const double Now = FPlatformTime::Seconds();
	for (const TObjectPtr<UNetConnection>& Connection : ClientConnections)
	{
		if (!Connection)
		{
			continue;
		}
		FKnownClient* Known = KnownClients.Find(Connection);
		if (!Known)
		{
			Known = &KnownClients.Add(Connection);
			Known->Remote = Connection->LowLevelGetRemoteAddress(true);
			Known->AcceptedSeconds = Now;
			FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=accepted remote=%s vport=%d connections=%d"), *Known->Remote, ListenVirtualPort, ClientConnections.Num()));
		}
		// ハンドシェイクの段ごとの手がかり。状態の変わり目と、最初のパケットを受けた時刻を出す。パケットが0のまま閉じたなら、ハンドシェイクの返事が届いていない。
		const EConnectionState State = Connection->GetConnectionState();
		if (State != Known->LastState)
		{
			Known->LastState = State;
			FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=accepted_state state=%s remote=%s after=%.2f in_packets=%d out_packets=%d"), TrueP2P::SteamDriver::StateName(State), *Known->Remote, Now - Known->AcceptedSeconds, Connection->InTotalPackets, Connection->OutTotalPackets));
		}
		if (Known->InPackets == 0 && Connection->InTotalPackets > 0)
		{
			FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=first_packet remote=%s after=%.2f"), *Known->Remote, Now - Known->AcceptedSeconds));
		}
		Known->InPackets = Connection->InTotalPackets;
		Known->OutPackets = Connection->OutTotalPackets;
		Known->LastReceiveSeconds = Connection->LastReceiveRealtime;
	}
	for (auto It = KnownClients.CreateIterator(); It; ++It)
	{
		const UNetConnection* Connection = It.Key().Get();
		if (!Connection || Connection->GetConnectionState() == USOCK_Closed)
		{
			const FKnownClient& Known = It.Value();
			FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=closed remote=%s vport=%d after=%.2f in_packets=%d out_packets=%d since_last_receive=%.2f"), *Known.Remote, ListenVirtualPort, Now - Known.AcceptedSeconds, Known.InPackets, Known.OutPackets, Known.LastReceiveSeconds > 0.0 ? Now - Known.LastReceiveSeconds : -1.0));
			It.RemoveCurrent();
		}
	}
}

void UTrueP2PSteamNetDriver::LowLevelSend(TSharedPtr<const FInternetAddr> Address, void* Data, int32 CountBits, FOutPacketTraits& Traits)
{
	// 同じ相手のピアへ、こちらから接続した接続と、相手のピアから接続してきた接続が並ぶと、標準は宛先の表を引いてどちらかを選ぶ。
	// こちらから接続した接続を選ぶと、ハンドシェイクの返事が相手のピアへ届かず、相手のピアからの接続がハンドシェイクを終えられない。SteamSocketsSubsystem.cppのGetSocketInfoにも衝突の注意がある。
	// そのため、受けた側の接続の中から宛先に合うものを自分で選び、その接続へ直に出す。
	UNetConnection* Target = TrueP2P::SteamDriver::FindIncomingFor(ClientConnections, Address);
	if (!Target)
	{
		Super::LowLevelSend(Address, Data, CountBits, Traits);
		return;
	}
	const uint8* SendData = reinterpret_cast<const uint8*>(Data);
	if (ConnectionlessHandler.IsValid())
	{
		const ProcessedPacket Processed = ConnectionlessHandler->OutgoingConnectionless(Address, reinterpret_cast<uint8*>(Data), CountBits, Traits);
		if (Processed.bError)
		{
			return;
		}
		SendData = Processed.Data;
		CountBits = Processed.CountBits;
	}
	if (CountBits <= 0)
	{
		return;
	}
	// 接続の送信は、接続のハンドシェイクの処理を通してから出す。ここでは既に済んでいるので、通さずに出す。
	const bool bHadHandler = Target->Handler.IsValid();
	const bool bPreviousRaw = bHadHandler && Target->Handler->GetRawSend();
	if (bHadHandler)
	{
		Target->Handler->SetRawSend(true);
	}
	Target->LowLevelSend(const_cast<uint8*>(SendData), CountBits, Traits);
	if (bHadHandler)
	{
		Target->Handler->SetRawSend(bPreviousRaw);
	}
	if (HandshakeRouteLogs < 8)
	{
		++HandshakeRouteLogs;
		FTrueP2PSteamDiag::Emit(FString::Printf(TEXT("step=handshake_reply remote=%s bytes=%d connections=%d"), *Address->ToString(true), FMath::DivideAndRoundUp(CountBits, 8), ClientConnections.Num()));
	}
}

void UTrueP2PSteamNetDriver::NotifyActorChannelOpen(UActorChannel* Channel, AActor* Actor)
{
	Super::NotifyActorChannelOpen(Channel, Actor);
	FTrueP2PNetDriverHooks::NotifyActorChannelOpen(this, Channel, Actor);
}

void UTrueP2PSteamNetDriver::ProcessRemoteFunction(AActor* Actor, UFunction* Function, void* Parameters, FOutParmRec* OutParms, FFrame* Stack, UObject* SubObject)
{
	if (FTrueP2PNetDriverHooks::ShouldSendToServerConnection(this, Actor, Function))
	{
		InternalProcessRemoteFunction(Actor, SubObject, ServerConnection, Function, Parameters, OutParms, Stack, false);
		return;
	}
	Super::ProcessRemoteFunction(Actor, Function, Parameters, OutParms, Stack, SubObject);
}

bool UTrueP2PSteamNetDriver::ShouldCallRemoteFunction(UObject* Object, UFunction* Function, const FReplicationFlags& RepFlags) const
{
	const TOptional<bool> Decision = FTrueP2PNetDriverHooks::ShouldCallRemoteFunction(this, Object, Function, RepFlags);
	return Decision.IsSet() ? Decision.GetValue() : Super::ShouldCallRemoteFunction(Object, Function, RepFlags);
}

bool UTrueP2PSteamNetDriver::ShouldClientDestroyActor(AActor* Actor, EChannelCloseReason CloseReason) const
{
	const TOptional<bool> Decision = FTrueP2PNetDriverHooks::ShouldClientDestroyActor(this, Actor, CloseReason);
	return Decision.IsSet() ? Decision.GetValue() : Super::ShouldClientDestroyActor(Actor, CloseReason);
}
