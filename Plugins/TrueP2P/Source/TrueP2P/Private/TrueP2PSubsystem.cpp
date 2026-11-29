// 公開関数、問い合わせ、プロトコルの出力の扱い。
// リッスンと接続はTrueP2PSubsystemLinks.cpp、ActorはTrueP2PSubsystemActors.cpp、引き継ぎとマップ移動はTrueP2PSubsystemHandover.cpp。
#include "TrueP2PSubsystem.h"

#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"
#include "TrueP2PIpConnector.h"
#include "TrueP2PLog.h"
#include "TrueP2PNetDriverHooks.h"
#include "TrueP2PPeerBeaconClient.h"
#include "TrueP2PSettings.h"

const FName UTrueP2PSubsystem::OffTag(TEXT("TrueP2P.Off"));

namespace TrueP2P::SubsystemDetail
{
	/** ビュー位置を通知する間隔。毎秒10回。 */
	constexpr double ViewLocationIntervalSeconds = 0.1;
	/** 1フレームの負荷を溜める数の上限。 */
	constexpr int32 MaxFrameCostSamples = 36000;

	static FString JoinPeers(const TArray<FTrueP2PPeerId>& Peers)
	{
		TArray<FString> Parts;
		for (const FTrueP2PPeerId PeerId : Peers)
		{
			Parts.Add(FString::FromInt(PeerId.Value));
		}
		return Parts.Num() > 0 ? FString::Join(Parts, TEXT(",")) : FString(TEXT("-"));
	}

	template<typename EnumType>
	static FString EnumName(EnumType Value)
	{
		return StaticEnum<EnumType>()->GetNameStringByValue(static_cast<int64>(Value));
	}
}

using namespace TrueP2P::SubsystemDetail;

void UTrueP2PSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	for (const FTrueP2PError& Error : GetMutableDefault<UTrueP2PSettings>()->ValidateAndReset())
	{
		ReportError(Error);
	}
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UTrueP2PSubsystem::Tick));
	// 代表ピアでないピアは、マップに置いたActorのBeginPlayの前にNetRoleを下げる。
	ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &UTrueP2PSubsystem::HandleWorldInitializedActors);
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTrueP2PSubsystem::HandlePostLoadMap);
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UTrueP2PSubsystem::HandlePreLoadMap);
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UTrueP2PSubsystem::HandleLevelAdded);
	LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddUObject(this, &UTrueP2PSubsystem::HandleLevelRemoved);
}

void UTrueP2PSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	FWorldDelegates::OnWorldInitializedActors.Remove(ActorsInitializedHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
	AttachToWorld(nullptr);
	// ゲームを閉じるときも、離脱の通知を接続を破棄する前に出し切る。
	FlushLeaveBeforeTeardown();
	DestroyTransport();
	Super::Deinitialize();
}

bool UTrueP2PSubsystem::StartSession(ETrueP2PNetMode Mode, TScriptInterface<ITrueP2PConnector> Connector)
{
	if (!ValidateConnector(Connector))
	{
		return false;
	}
	if (!AcceptRequest(Protocol.RequestStart(MakeProtocolConfig(Mode, Connector), NowSeconds())))
	{
		return false;
	}
	ActiveConnector = Connector;
	PrepareNewSession();
	OpenListen();
	ProcessOutput();
	return true;
}

bool UTrueP2PSubsystem::JoinSession(ETrueP2PNetMode Mode, TScriptInterface<ITrueP2PConnector> Connector, const FString& Address)
{
	if (!ValidateConnector(Connector))
	{
		return false;
	}
	if (!AcceptRequest(Protocol.RequestJoin(MakeProtocolConfig(Mode, Connector), Address, NowSeconds())))
	{
		return false;
	}
	ActiveConnector = Connector;
	PrepareNewSession();
	OpenListen();
	ProcessOutput();
	return true;
}

bool UTrueP2PSubsystem::LeaveSession()
{
	const bool bAccepted = AcceptRequest(Protocol.RequestLeave(NowSeconds()));
	// 離脱の通知は接続の送信キューに入っただけ。次の周期を待たずに、今出す。
	FlushAllLinks();
	return bAccepted;
}

bool UTrueP2PSubsystem::TravelToMap(const FString& Map, const FString& Options)
{
	return AcceptRequest(Protocol.RequestTravel(Map, Options, NowSeconds()));
}

bool UTrueP2PSubsystem::ReportViolation(FTrueP2PPeerId PeerId, FName Kind)
{
	return AcceptRequest(Protocol.ReportViolation(PeerId, Kind, NowSeconds()));
}

bool UTrueP2PSubsystem::ReportValid(FTrueP2PPeerId PeerId, FName Kind)
{
	return AcceptRequest(Protocol.ReportValid(PeerId, Kind));
}

bool UTrueP2PSubsystem::SubmitIntegrityValue(FName Name, int64 Value)
{
	return AcceptRequest(Protocol.SubmitIntegrityValue(Name, Value));
}

ETrueP2PNetMode UTrueP2PSubsystem::GetNetMode() const
{
	return Protocol.GetMode();
}

bool UTrueP2PSubsystem::IsRepresentative() const
{
	return Protocol.IsRepresentative();
}

FTrueP2PPeerId UTrueP2PSubsystem::GetPeerIdOf(const AActor* Actor) const
{
	if (!Actor || GetSessionState() == ETrueP2PSessionState::Idle)
	{
		return FTrueP2PPeerId();
	}
	if (const FTrueP2PLedgerEntry* Entry = Ledger.Find(Actor))
	{
		return Entry->OwnerPeerId;
	}
	return Actor->HasAuthority() ? GetLocalPeerId() : FTrueP2PPeerId();
}

FTrueP2PPeerId UTrueP2PSubsystem::GetRpcSender() const
{
	// 受けたパケットの処理の中だけ、届いた接続が分かる。その接続のBeaconのActorが相手のピアのIDを持つ。
	const UNetConnection* Connection = FTrueP2PNetDriverHooks::GetReceivingConnection();
	const ATrueP2PPeerBeaconClient* Beacon = Connection ? Cast<ATrueP2PPeerBeaconClient>(Connection->OwningActor) : nullptr;
	return Beacon ? Beacon->PeerId : FTrueP2PPeerId();
}

double UTrueP2PSubsystem::GetSharedTimeSeconds() const
{
	const double Now = NowSeconds();
	return GetSessionState() == ETrueP2PSessionState::Idle ? Now : Protocol.GetSharedSeconds(Now);
}

double UTrueP2PSubsystem::GetPingMs(FTrueP2PPeerId PeerId) const
{
	const ATrueP2PPeerBeaconClient* Beacon = FindAnyBeacon(PeerId);
	const UNetConnection* Connection = Beacon ? Beacon->GetNetConnection() : nullptr;
	return Connection ? Connection->AvgLag * 1000.0 : -1.0;
}

bool UTrueP2PSubsystem::AcceptRequest(const FTrueP2PStatus& Status)
{
	if (Status.IsError())
	{
		ReportError(Status.GetError());
	}
	ProcessOutput();
	return Status.IsOk();
}

void UTrueP2PSubsystem::PrepareNewSession()
{
	// 前のセッションのリッスンが閉じる前に始めたときは、ここで閉じる。
	DestroyTransport();
	Ledger.Reset();
	PendingBinds.Reset();
	PendingHandoverAcks.Reset();
	RemoteVisibleLevels.Reset();
	FrameCost.Reset();
	ListenPort = INDEX_NONE;
#if !UE_BUILD_SHIPPING
	BlockedPeers.Reset();
#endif
}

bool UTrueP2PSubsystem::ValidateConnector(const TScriptInterface<ITrueP2PConnector>& Connector)
{
	UObject* Object = Connector.GetObject();
	if (!Object || !Object->GetClass()->ImplementsInterface(UTrueP2PConnector::StaticClass()))
	{
		ReportError(FTrueP2PError::Make(ETrueP2PError::InvalidArgument, FTrueP2PPeerId(), TEXT("The connector is not valid.")));
		return false;
	}
	const int32 Version = ITrueP2PConnector::Execute_GetInterfaceVersion(Object);
	const TSubclassOf<UNetDriver> DriverClass = ITrueP2PConnector::Execute_GetNetDriverClass(Object);
	if (Version != ITrueP2PConnector::CurrentInterfaceVersion || !DriverClass)
	{
		ReportError(FTrueP2PError::Make(ETrueP2PError::ConnectorError, FTrueP2PPeerId(), FString::Printf(TEXT("version=%d driver=%s"), Version, *GetNameSafe(DriverClass))));
		return false;
	}
	return true;
}

FTrueP2PProtocolConfig UTrueP2PSubsystem::MakeProtocolConfig(ETrueP2PNetMode Mode, const TScriptInterface<ITrueP2PConnector>& Connector) const
{
	const UTrueP2PSettings* Settings = GetDefault<UTrueP2PSettings>();
	FTrueP2PProtocolConfig Config;
	Config.Mode = Mode;
	Config.MaxPlayers = Settings->MaxPlayers;
	Config.JoinTimeoutSeconds = Settings->JoinTimeoutSeconds;
	Config.PeerTimeoutSeconds = Settings->PeerTimeoutSeconds;
	Config.PartitionGraceSeconds = Settings->PartitionGraceSeconds;
	Config.TimeSyncIntervalSeconds = Settings->TimeSyncIntervalSeconds;
	Config.IntegrityValueIntervalSeconds = Settings->IntegrityValueIntervalSeconds;
	Config.Integrity.Threshold = Settings->IntegrityThreshold;
	Config.Integrity.GraceSeconds = Settings->IntegrityGraceSeconds;
	Config.Integrity.AnswerSeconds = Settings->IntegrityAnswerSeconds;
	Config.Integrity.InquiryIntervalSeconds = Settings->IntegrityInquiryIntervalSeconds;
	if (Cast<UTrueP2PIpConnector>(Connector.GetObject()))
	{
		// IPの接続先は、参加先が見た送り元のIPアドレスで直す。
		Config.ResolveAddress = &UTrueP2PIpConnector::ResolveAddress;
	}
	return Config;
}

void UTrueP2PSubsystem::ReportError(const FTrueP2PError& Error)
{
	TrueP2P::LogError(Error);
	OnError.Broadcast(Error);
}

bool UTrueP2PSubsystem::Tick(float DeltaSeconds)
{
	const double Now = NowSeconds();
	ON_SCOPE_EXIT
	{
		// 前のフレームのNetDriverの処理と、この呼び出しの処理を合わせて1フレームの負荷とする。
		const double Cost = FTrueP2PNetDriverHooks::TakeCost() + (NowSeconds() - Now);
		if (GetSessionState() != ETrueP2PSessionState::Idle)
		{
			// 長いセッションで溜め続けないよう、毎秒60回で10分ほどの数で区切る。
			if (FrameCost.Num() >= TrueP2P::SubsystemDetail::MaxFrameCostSamples)
			{
				FrameCost.Reset();
			}
			FrameCost.Add(Cost * 1000.0);
		}
	};
	FlushPendingCloses(Now);
	if (GetSessionState() != ETrueP2PSessionState::Idle)
	{
		Protocol.Tick(Now);
	}
	else if (TransportCloseAtSeconds > 0.0 && Now >= TransportCloseAtSeconds)
	{
		PrepareNewSession();
	}
	ProcessOutput();
	TickHandover(Now);
	TickMeasurement(Now);
	TickTravel(Now);
	if (Now >= NextViewLocationSeconds)
	{
		NextViewLocationSeconds = Now + ViewLocationIntervalSeconds;
		SendViewLocation();
		Ledger.RemoveStale();
	}
	return true;
}

void UTrueP2PSubsystem::ProcessOutput()
{
	// 使う側のイベントの中から公開関数が呼ばれても、外側の繰り返しが続きを取り出す。
	if (bProcessingOutput)
	{
		return;
	}
	TGuardValue<bool> Guard(bProcessingOutput, true);
	for (FTrueP2PProtocolOutput Output = Protocol.ConsumeOutput(); Output.Actions.Num() > 0 || Output.Events.Num() > 0; Output = Protocol.ConsumeOutput())
	{
		for (const FTrueP2PProtocolAction& Action : Output.Actions)
		{
			ApplyAction(Action);
		}
		for (const FTrueP2PProtocolEvent& Event : Output.Events)
		{
			HandleProtocolEvent(Event);
		}
	}
}

void UTrueP2PSubsystem::HandleProtocolEvent(const FTrueP2PProtocolEvent& Event)
{
	switch (Event.Type)
	{
	case ETrueP2PProtocolEventType::StateChanged:
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_STATE from=%s to=%s peer=%d"), *EnumName(Event.FromState), *EnumName(Event.ToState), GetLocalPeerId().Value);
		break;
	case ETrueP2PProtocolEventType::SessionReady:
		HandleSessionReady();
		break;
	case ETrueP2PProtocolEventType::SessionEnded:
		HandleSessionEnded(Event.EndReason);
		break;
	case ETrueP2PProtocolEventType::Error:
		ReportError(Event.Error);
		break;
	case ETrueP2PProtocolEventType::MembersChanged:
		LogMembers();
		break;
	case ETrueP2PProtocolEventType::LinkIdentified:
		HandleLinkIdentified(Event.LinkId, Event.PeerId);
		break;
	case ETrueP2PProtocolEventType::TravelRequested:
		StartTravel(Event.Map, Event.Options);
		break;
	case ETrueP2PProtocolEventType::ExternalMessage:
		HandleExternalMessage(Event);
		break;
	case ETrueP2PProtocolEventType::IntegrityStep:
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_INTEGRITY step=%s peer=%d kind=%s initiator=%d reached=%d local=%d"), *Event.Step.ToString(), Event.PeerId.Value, *Event.Kind.ToString(), Event.OtherPeerId.Value, Event.bReached ? 1 : 0, GetLocalPeerId().Value);
		break;
	case ETrueP2PProtocolEventType::PartitionDecided:
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_PARTITION peer=%d continue=%d continuing=%s removed=%s"), Event.PeerId.Value, Event.bContinue ? 1 : 0, *JoinPeers(Event.Continuing), *JoinPeers(Event.Removed));
		break;
	default:
		HandlePeerEvent(Event);
		break;
	}
}

void UTrueP2PSubsystem::HandlePeerEvent(const FTrueP2PProtocolEvent& Event)
{
	UObject* Connector = ActiveConnector.GetObject();
	switch (Event.Type)
	{
	case ETrueP2PProtocolEventType::PeerJoined:
		OnPeerJoined.Broadcast(Event.PeerId);
		break;
	case ETrueP2PProtocolEventType::PeerLeft:
		// 離脱したピアのActorを片付ける前に通知する。
		OnPeerLeft.Broadcast(Event.PeerId, Event.LeftReason);
		RemoteVisibleLevels.Remove(Event.PeerId);
		HandleOrphans();
		break;
	case ETrueP2PProtocolEventType::PeerKicked:
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_INTEGRITY step=kicked peer=%d kind=%s"), Event.PeerId.Value, *Event.Kind.ToString());
		OnPeerKicked.Broadcast(Event.PeerId, Event.Kind);
		if (Connector)
		{
			ITrueP2PConnector::Execute_OnViolationConfirmed(Connector, Event.Map, Event.Kind);
		}
		HandleOrphans();
		break;
	case ETrueP2PProtocolEventType::RepresentativeChanged:
		// プロトコルのイベントは、PeerIdが新しい代表ピア、OtherPeerIdが前の代表ピア。
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_REPRESENTATIVE previous=%d new=%d local=%d"), Event.OtherPeerId.Value, Event.PeerId.Value, GetLocalPeerId().Value);
		OnRepresentativeChanged.Broadcast(Event.OtherPeerId, Event.PeerId);
		if (const FTrueP2PMember* Member = Protocol.GetMemberList().Members.FindByPredicate([NewPeer = Event.PeerId](const FTrueP2PMember& Each) { return Each.PeerId == NewPeer; }); Member && Connector)
		{
			ITrueP2PConnector::Execute_OnRepresentativeChanged(Connector, Member->Address);
		}
		HandleOrphans();
		break;
	case ETrueP2PProtocolEventType::InquiryRejected:
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_INTEGRITY step=rejected peer=%d kind=%s"), Event.PeerId.Value, *Event.Kind.ToString());
		OnIntegrityInquiryRejected.Broadcast(Event.PeerId, Event.Kind);
		break;
	default:
		break;
	}
}

void UTrueP2PSubsystem::HandleSessionReady()
{
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_READY peer=%d representative=%d peers=%d"), GetLocalPeerId().Value, GetRepresentativePeerId().Value, GetPeers().Num());
	UWorld* World = GetGameInstance()->GetWorld();
	AttachToWorld(World);
	if (World && !IsRepresentative())
	{
		// 入った時点で開いていたマップでも、代表ピアのものになったActorのNetRoleを下げる。BeginPlayは走り終えている。
		DemotePlacedActors(World);
	}
	BindOwnedActors();
	OnSessionReady.Broadcast();
}

void UTrueP2PSubsystem::HandleSessionEnded(ETrueP2PSessionEndReason Reason)
{
	bTravelPending = false;
	EndMeasurement();
	// 離脱の通知が出ていくのを待ってから、リッスンを閉じる。
	TransportCloseAtSeconds = NowSeconds() + CloseFlushSeconds;
	OnSessionEnded.Broadcast(Reason);
}

void UTrueP2PSubsystem::LogMembers() const
{
	const FTrueP2PMemberList& List = Protocol.GetMemberList();
	TArray<FString> Parts;
	for (const FTrueP2PMember& Member : List.Members)
	{
		Parts.Add(FString::Printf(TEXT("%d%s"), Member.PeerId.Value, Member.bJoined ? TEXT("") : TEXT("?")));
	}
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_MEMBERS peer=%d representative=%d version=%u members=%s"), GetLocalPeerId().Value, List.Representative.Value, List.Version, *FString::Join(Parts, TEXT(",")));
}

double UTrueP2PSubsystem::NowSeconds()
{
	return FPlatformTime::Seconds();
}

FString UTrueP2PSubsystem::DescribeStatus() const
{
	TArray<FString> Lines;
	const FTrueP2PLatencySummary Cost = FrameCost.Summarize();
	Lines.Add(FString::Printf(TEXT("state=%s mode=%s peer=%d representative=%d ledger=%d frames=%d cost_median_ms=%.3f cost_p95_ms=%.3f cost_max_ms=%.3f"), *EnumName(GetSessionState()), *EnumName(GetNetMode()), GetLocalPeerId().Value,
		GetRepresentativePeerId().Value, Ledger.Num(), Cost.Count, Cost.MedianMs, Cost.P95Ms, Cost.MaxMs));
	for (const FTrueP2PPeerId PeerId : GetPeers())
	{
		const ATrueP2PPeerBeaconClient* Beacon = FindAnyBeacon(PeerId);
		const UNetConnection* Connection = Beacon ? Beacon->GetNetConnection() : nullptr;
		const float Loss = Connection ? Connection->GetInLossPercentage().GetAvgLossPercentage() : 0.0f;
		Lines.Add(FString::Printf(TEXT("peer=%d ping_ms=%.1f in_loss=%.2f"), PeerId.Value, GetPingMs(PeerId), Loss));
	}
	return FString::Join(Lines, TEXT("\n"));
}

#if !UE_BUILD_SHIPPING
void UTrueP2PSubsystem::DebugDisconnect(FTrueP2PPeerId PeerId)
{
	// その相手のピアとの接続だけを切り、再接続しない。ネットワーク分断のテストに使う。
	BlockedPeers.Add(PeerId);
	TArray<int32> Closing;
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		if (Pair.Value && Pair.Value->PeerId == PeerId)
		{
			Closing.Add(Pair.Key);
		}
	}
	for (const int32 LinkId : Closing)
	{
		CloseLink(LinkId);
		Protocol.HandleLinkClosed(LinkId, NowSeconds());
	}
	ProcessOutput();
}

void UTrueP2PSubsystem::DebugFakeViolation(FTrueP2PPeerId PeerId, FName Kind)
{
	ReportViolation(PeerId, Kind);
}
#endif
