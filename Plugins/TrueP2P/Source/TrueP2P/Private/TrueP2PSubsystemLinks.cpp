// リッスンと接続。プロトコルが要求する接続、送信、切断をBeaconで行い、Beaconの出来事をプロトコルへ返す。
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "HAL/PlatformProcess.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TrueP2PLog.h"
#include "TrueP2PPeerBeaconClient.h"
#include "TrueP2PPeerBeaconHost.h"
#include "TrueP2PPeerBeaconHostObject.h"
#include "TrueP2PSettings.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::SubsystemLinks
{
	/** リッスンのポートを試す回数。 */
	constexpr int32 ListenTries = 16;
}

using namespace TrueP2P::SubsystemLinks;

FName UTrueP2PSubsystem::EnsureDriverDefinition()
{
	// NetDriverの定義は、実行中に足す。プロジェクトの設定ファイルに書かせない。
	UObject* Connector = ActiveConnector.GetObject();
	const TSubclassOf<UNetDriver> DriverClass = ITrueP2PConnector::Execute_GetNetDriverClass(Connector);
	const FName DefinitionName(*FString::Printf(TEXT("TrueP2PDriver_%s"), *DriverClass->GetName()));
	const bool bExists = GEngine->NetDriverDefinitions.ContainsByPredicate([DefinitionName](const FNetDriverDefinition& Each) { return Each.DefName == DefinitionName; });
	if (!bExists)
	{
		FNetDriverDefinition Definition;
		Definition.DefName = DefinitionName;
		Definition.DriverClassName = FName(*DriverClass->GetPathName());
		Definition.DriverClassNameFallback = Definition.DriverClassName;
		GEngine->NetDriverDefinitions.Add(Definition);
	}
	return DefinitionName;
}

void UTrueP2PSubsystem::OpenListen()
{
	DriverDefinitionName = EnsureDriverDefinition();
	// マップ移動の後は、一覧に載せた接続先を変えないように、同じポートだけで開く。
	const bool bReopen = ListenPort != INDEX_NONE;
	int32 BasePort = bReopen ? ListenPort : GetDefault<UTrueP2PSettings>()->IpBasePort;
	if (!bReopen)
	{
		FParse::Value(FCommandLine::Get(), TEXT("TrueP2PPort="), BasePort);
		BasePort = PreferredBasePort != INDEX_NONE ? PreferredBasePort : BasePort;
	}
	const int32 Tries = bReopen ? 1 : ListenTries;
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		if (TryListenOn(BasePort + Try))
		{
			const FString Address = ITrueP2PConnector::Execute_GetLocalAddress(ActiveConnector.GetObject(), ListenPort);
			Protocol.HandleListenOpened(Address, NowSeconds());
			return;
		}
	}
	Protocol.HandleListenFailed(FString::Printf(TEXT("ports %d to %d"), BasePort, BasePort + Tries - 1), NowSeconds());
}

bool UTrueP2PSubsystem::TryListenOn(int32 Port)
{
	UWorld* World = GetGameInstance()->GetWorld();
	ATrueP2PPeerBeaconHost* NewHost = World ? World->SpawnActor<ATrueP2PPeerBeaconHost>() : nullptr;
	if (!NewHost)
	{
		return false;
	}
	NewHost->SetDefinitionName(DriverDefinitionName);
	NewHost->ListenPort = Port;
	if (!NewHost->InitHost())
	{
		NewHost->DestroyBeacon();
		return false;
	}
	Host = NewHost;
	ListenPort = Host->GetListenPort();
	HostObject = World->SpawnActor<ATrueP2PPeerBeaconHostObject>();
	Host->RegisterHost(HostObject);
	Host->PauseBeaconRequests(false);
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_LISTEN port=%d driver=%s"), ListenPort, *Host->GetNetDriverName().ToString());
	return true;
}

void UTrueP2PSubsystem::ApplyAction(const FTrueP2PProtocolAction& Action)
{
	switch (Action.Type)
	{
	case ETrueP2PProtocolActionType::Connect:
		ConnectTo(Action.ConnectId, Action.Address);
		break;
	case ETrueP2PProtocolActionType::Send:
		if (const TObjectPtr<ATrueP2PPeerBeaconClient>* Beacon = Links.Find(Action.LinkId))
		{
			(*Beacon)->SendControl(Action.Bytes);
		}
		break;
	case ETrueP2PProtocolActionType::Close:
		CloseLink(Action.LinkId);
		break;
	}
}

void UTrueP2PSubsystem::ConnectTo(int32 ConnectId, const FString& Address)
{
	UWorld* World = GetGameInstance()->GetWorld();
	ATrueP2PPeerBeaconClient* Beacon = World ? World->SpawnActor<ATrueP2PPeerBeaconClient>() : nullptr;
#if !UE_BUILD_SHIPPING
	const bool bBlocked = IsBlockedPeerAddress(Address);
#else
	const bool bBlocked = false;
#endif
	if (!Beacon || bBlocked)
	{
		if (Beacon)
		{
			Beacon->DestroyBeacon();
		}
		Protocol.HandleConnectFailed(ConnectId, NowSeconds());
		return;
	}
	Beacon->SetDefinitionName(DriverDefinitionName);
	Beacon->ConnectId = ConnectId;
	Beacon->LinkId = NextLinkId++;
	FURL URL(nullptr, *ITrueP2PConnector::Execute_MakeURL(ActiveConnector.GetObject(), Address), TRAVEL_Absolute);
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_CONNECT address=%s link=%d"), *Address, Beacon->LinkId);
	if (!URL.Valid || !Beacon->InitClient(URL))
	{
		Beacon->DestroyBeacon();
		Protocol.HandleConnectFailed(ConnectId, NowSeconds());
		return;
	}
	PendingBeacons.Add(Beacon);
}

void UTrueP2PSubsystem::CloseLink(int32 LinkId)
{
	TObjectPtr<ATrueP2PPeerBeaconClient> Beacon;
	if (!Links.RemoveAndCopyValue(LinkId, Beacon) || !Beacon)
	{
		return;
	}
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_DISCONNECTED peer=%d link=%d by=local"), Beacon->PeerId.Value, LinkId);
	CloseBeacon(Beacon, CloseFlushSeconds);
}

void UTrueP2PSubsystem::CloseBeacon(ATrueP2PPeerBeaconClient* Beacon, double DelaySeconds)
{
	// 番号を外し、この後の出来事をプロトコルへ渡さない。送ったものが出ていくまで待ってから閉じる。
	Beacon->LinkId = INDEX_NONE;
	PendingBeacons.Remove(Beacon);
	PendingCloses.Emplace(Beacon, NowSeconds() + DelaySeconds);
}

void UTrueP2PSubsystem::FlushPendingCloses(double Now)
{
	for (int32 Index = PendingCloses.Num() - 1; Index >= 0; --Index)
	{
		ATrueP2PPeerBeaconClient* Beacon = PendingCloses[Index].Key.Get();
		if (Beacon && Now < PendingCloses[Index].Value)
		{
			continue;
		}
		PendingCloses.RemoveAtSwap(Index);
		if (!Beacon)
		{
			continue;
		}
		if (Beacon->bHostSide && HostObject)
		{
			HostObject->DisconnectClient(Beacon);
			continue;
		}
		Beacon->DestroyBeacon();
	}
}

void UTrueP2PSubsystem::FlushAllLinks()
{
	// 閉じる途中のBeaconも出す。離脱すると、プロトコルは離脱の通知を溜めた直後に全部の接続を閉じるので、通知の載ったBeaconはLinksから外れて
	// PendingClosesにある。ここで出さないと、マップを移るときにWorldごと破棄されて、通知が誰にも届かない。
	TArray<const ATrueP2PPeerBeaconClient*> Beacons;
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		Beacons.Add(Pair.Value);
	}
	for (const TPair<TWeakObjectPtr<ATrueP2PPeerBeaconClient>, double>& Pending : PendingCloses)
	{
		Beacons.Add(Pending.Key.Get());
	}
	for (const ATrueP2PPeerBeaconClient* Beacon : Beacons)
	{
		if (!IsValid(Beacon))
		{
			continue;
		}
		// 終わるときは、閉じる途中のBeaconのNetDriverが先に破棄されていることがある。破棄された接続は出せないので飛ばす。
		UNetConnection* Connection = Beacon->GetNetConnection();
		if (Connection && Connection->Driver && Connection->GetConnectionState() != USOCK_Closed)
		{
			Connection->FlushNet(true);
		}
	}
}

void UTrueP2PSubsystem::HandlePreLoadMap(const FString& MapName)
{
	FlushLeaveBeforeTeardown();
}

void UTrueP2PSubsystem::FlushLeaveBeforeTeardown()
{
	// 離脱した直後だけ。出ていくのを待つフラグは、離脱したときに置く。フラグを外して、2回目以降は何もしない。
	if (TransportCloseAtSeconds <= 0.0)
	{
		return;
	}
	const double RemainingSeconds = TransportCloseAtSeconds - NowSeconds();
	// 次の周期で接続を閉じる。この後の呼び出しは、待つ時間が残っていないので何もしない。
	TransportCloseAtSeconds = NowSeconds();
	FlushAllLinks();
	// 出し切った通知が、通信の側で相手のピアへ出ていくのを待つ。待つのは、1回の離脱につきこの1回だけ。
	if (RemainingSeconds > 0.0)
	{
		FPlatformProcess::Sleep(static_cast<float>(FMath::Min(RemainingSeconds, LeaveFlushWaitSeconds))); // TRUEP2P-ALLOW: F7 Worldが破棄される前の同期の処理で、通信の側が送り終えた通知を受け取る手段が無い。離脱につき1回だけ
	}
}

void UTrueP2PSubsystem::DestroyTransport()
{
	// マップ移動の前と、セッションを離脱した後。BeaconのActorを古いWorldに残さない。
	TArray<ATrueP2PPeerBeaconClient*> Beacons;
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		Beacons.Add(Pair.Value);
	}
	Beacons.Append(PendingBeacons);
	for (const TPair<TWeakObjectPtr<ATrueP2PPeerBeaconClient>, double>& Pending : PendingCloses)
	{
		Beacons.Add(Pending.Key.Get());
	}
	for (ATrueP2PPeerBeaconClient* Beacon : Beacons)
	{
		// リッスン側のBeaconは、リッスンのNetDriverと一緒に消える接続のインスタンス。Actorだけを消す。
		if (IsValid(Beacon) && Beacon->bHostSide)
		{
			Beacon->Destroy();
		}
		else if (IsValid(Beacon))
		{
			Beacon->DestroyBeacon();
		}
	}
	if (Host)
	{
		Host->DestroyBeacon();
	}
	if (HostObject)
	{
		HostObject->Destroy();
	}
	Links.Reset();
	PendingBeacons.Reset();
	PendingCloses.Reset();
	Host = nullptr;
	HostObject = nullptr;
	TransportCloseAtSeconds = 0.0;
}

void UTrueP2PSubsystem::HandleOutgoingConnected(ATrueP2PPeerBeaconClient* Beacon)
{
	if (PendingBeacons.Remove(Beacon) == 0)
	{
		return;
	}
	Links.Add(Beacon->LinkId, Beacon);
	Protocol.HandleLinkOpened(Beacon->LinkId, Beacon->ConnectId, FString(), NowSeconds());
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleOutgoingFailed(ATrueP2PPeerBeaconClient* Beacon)
{
	const int32 LinkId = Beacon->LinkId;
	if (PendingBeacons.Contains(Beacon))
	{
		CloseBeacon(Beacon, 0.0);
		Protocol.HandleConnectFailed(Beacon->ConnectId, NowSeconds());
	}
	else if (LinkId != INDEX_NONE && Links.Remove(LinkId) > 0)
	{
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_DISCONNECTED peer=%d link=%d by=remote"), Beacon->PeerId.Value, LinkId);
		CloseBeacon(Beacon, 0.0);
		Protocol.HandleLinkClosed(LinkId, NowSeconds());
	}
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleIncomingConnected(ATrueP2PPeerBeaconClient* Beacon, const FString& RemoteHost)
{
	if (GetSessionState() == ETrueP2PSessionState::Idle)
	{
		return;
	}
	Beacon->bHostSide = true;
	Beacon->LinkId = NextLinkId++;
	Links.Add(Beacon->LinkId, Beacon);
	Protocol.HandleLinkOpened(Beacon->LinkId, INDEX_NONE, RemoteHost, NowSeconds());
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleIncomingClosed(ATrueP2PPeerBeaconClient* Beacon)
{
	const int32 LinkId = Beacon->LinkId;
	if (LinkId == INDEX_NONE || Links.Remove(LinkId) == 0)
	{
		return;
	}
	Beacon->LinkId = INDEX_NONE;
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_DISCONNECTED peer=%d link=%d by=remote"), Beacon->PeerId.Value, LinkId);
	Protocol.HandleLinkClosed(LinkId, NowSeconds());
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleControlBytes(ATrueP2PPeerBeaconClient* Beacon, const TArray<uint8>& Bytes)
{
	const int32 LinkId = Beacon->LinkId;
	if (LinkId == INDEX_NONE || !Links.Contains(LinkId))
	{
		return;
	}
#if !UE_BUILD_SHIPPING
	if (!Beacon->PeerId.IsValid() && IsBlockedHello(Bytes))
	{
		CloseLink(LinkId);
		return;
	}
#endif
	Protocol.HandleBytes(LinkId, Bytes, NowSeconds());
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleLinkIdentified(int32 LinkId, FTrueP2PPeerId PeerId)
{
	const TObjectPtr<ATrueP2PPeerBeaconClient>* Found = Links.Find(LinkId);
	ATrueP2PPeerBeaconClient* Beacon = Found ? Found->Get() : nullptr;
	if (!Beacon)
	{
		return;
	}
	Beacon->PeerId = PeerId;
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_CONNECTED peer=%d link=%d direction=%s"), PeerId.Value, LinkId, Beacon->bHostSide ? TEXT("incoming") : TEXT("outgoing"));
	if (Beacon->bHostSide)
	{
		return;
	}
	// 自分が読み込んだLevelを通知する。相手のピアは、自分からの接続の見え方を直す。
	SendVisibleLevels(PeerId);
	// ハンドシェイクの前に届いたレプリカのオーナーを、ここで埋める。レプリカは届いた接続のNetDriverへ結び付いている。
	// 再接続した接続では、ハンドシェイクの前に同じActorが送り直されて届く。オーナーが分かったここで、前の接続の古いレプリカを置き換える。
	const FName DriverName = Beacon->GetNetDriverName();
	for (AActor* Actor : Ledger.GetActorsOf(FTrueP2PPeerId()))
	{
		if (Actor->GetNetDriverName() != DriverName)
		{
			continue;
		}
		FTrueP2PLedgerEntry* Entry = Ledger.Find(Actor);
		AActor* Previous = Ledger.FindByGuid(PeerId, Entry->OwnerNetGuid);
		Entry->OwnerPeerId = PeerId;
		if (Previous && Previous != Actor)
		{
			UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_BIND actor=%s owner=%d guid=%llu replaced=%s"), *Actor->GetName(), PeerId.Value, Entry->OwnerNetGuid, *Previous->GetName());
			RemoveStaleReplica(*Previous, *Actor);
		}
	}
}

ATrueP2PPeerBeaconClient* UTrueP2PSubsystem::FindOutgoingBeacon(FTrueP2PPeerId PeerId) const
{
	const int32 LinkId = Protocol.GetOutgoingLinkOf(PeerId);
	const TObjectPtr<ATrueP2PPeerBeaconClient>* Found = Links.Find(LinkId);
	return Found ? Found->Get() : nullptr;
}

ATrueP2PPeerBeaconClient* UTrueP2PSubsystem::FindAnyBeacon(FTrueP2PPeerId PeerId) const
{
	if (ATrueP2PPeerBeaconClient* Outgoing = FindOutgoingBeacon(PeerId))
	{
		return Outgoing;
	}
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		if (Pair.Value && Pair.Value->PeerId == PeerId && PeerId.IsValid())
		{
			return Pair.Value;
		}
	}
	return nullptr;
}

FTrueP2PPeerId UTrueP2PSubsystem::FindPeerOfDriver(const UNetDriver* Driver) const
{
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		if (Pair.Value && !Pair.Value->bHostSide && Pair.Value->GetNetDriver() == Driver)
		{
			return Pair.Value->PeerId;
		}
	}
	return FTrueP2PPeerId();
}

#if !UE_BUILD_SHIPPING
bool UTrueP2PSubsystem::IsBlockedPeerAddress(const FString& Address) const
{
	const FTrueP2PMember* Member = Protocol.GetMemberList().Members.FindByPredicate([&Address](const FTrueP2PMember& Each) { return Each.Address == Address; });
	return Member && BlockedPeers.Contains(Member->PeerId);
}

bool UTrueP2PSubsystem::IsBlockedHello(const TArray<uint8>& Bytes) const
{
	if (BlockedPeers.Num() == 0)
	{
		return false;
	}
	const TTrueP2PResult<FTrueP2PMessage> Decoded = TrueP2P::DecodeMessage(Bytes, FTrueP2PPeerId());
	const FTrueP2PHelloMessage* Hello = Decoded.IsOk() ? Decoded.GetValue().TryGet<FTrueP2PHelloMessage>() : nullptr;
	return Hello && BlockedPeers.Contains(Hello->PeerId);
}
#endif
