// レイテンシ計測の開始処理と進め方。
// プラグインのセッションの中では、代表ピアが始め、各ピアが自分のプローブをスポーンする。
// 標準のListen Serverでは、プラグインのセッションは無い。ホストがピアごとに、そのピアのPlayerControllerをオーナーにしたプローブをスポーンし、
// クライアントは自分のプローブが届いたら計測を始める。同じプローブと同じ数え方で、2つのモードを比べるため。
#include "EngineUtils.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "Misc/Paths.h"
#include "TrueP2PLatencyProbe.h"
#include "TrueP2PLog.h"
#include "TrueP2PMeasurement.h"
#include "TrueP2PPeerBeaconClient.h"
#include "TrueP2PPeerBeaconHost.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::SubsystemMeasure
{
	/** 相手のピアごとに測る間隔。 */
	constexpr double SampleIntervalSeconds = 1.0;
	/** 1回の計測の長さの上限。 */
	constexpr float MaxDurationSeconds = 3600.0f;
	/** 標準のListen Serverでのモードの名前。CSVの名前と先頭に書く。 */
	const TCHAR* const StandardModeName = TEXT("StandardListenServer");

	static int32 PlayerIdOf(const APlayerController* Controller)
	{
		return Controller && Controller->PlayerState ? Controller->PlayerState->GetPlayerId() : -1;
	}
}

using namespace TrueP2P::SubsystemMeasure;

bool UTrueP2PSubsystem::StartMeasurement(float DurationSeconds)
{
	const bool bStandard = IsStandardListenServerHost();
	const FTrueP2PStatus Allowed = bStandard ? FTrueP2PStatus::Ok() : CheckMeasurementCaller();
	if (Allowed.IsOk() && !(DurationSeconds > 0.0f && DurationSeconds <= MaxDurationSeconds))
	{
		return AcceptRequest(FTrueP2PError::Make(ETrueP2PError::InvalidArgument, GetLocalPeerId(), TEXT("StartMeasurement needs 0 to 3600 seconds.")));
	}
	if (!AcceptRequest(Allowed))
	{
		return false;
	}
	const uint32 RunId = ++MeasurementRunCounter;
	if (bStandard)
	{
		StartStandardMeasurement(RunId, DurationSeconds);
		return true;
	}
	SendExternal(FTrueP2PPeerId(), TrueP2P::EncodeMessage(FTrueP2PMeasureStartMessage{ RunId, DurationSeconds }));
	BeginMeasurement(RunId, DurationSeconds);
	ProcessOutput();
	return true;
}

bool UTrueP2PSubsystem::StopMeasurement()
{
	const bool bStandard = IsStandardListenServerHost();
	FTrueP2PStatus Allowed = bStandard ? FTrueP2PStatus::Ok() : CheckMeasurementCaller();
	if (Allowed.IsOk() && !Measurement)
	{
		Allowed = FTrueP2PError::Make(ETrueP2PError::WrongState, GetLocalPeerId(), TEXT("No measurement is running."));
	}
	if (!AcceptRequest(Allowed))
	{
		return false;
	}
	if (!bStandard)
	{
		SendExternal(FTrueP2PPeerId(), TrueP2P::EncodeMessage(FTrueP2PMeasureStopMessage{ Measurement->GetRunId() }));
	}
	EndMeasurement();
	ProcessOutput();
	return true;
}

bool UTrueP2PSubsystem::IsStandardListenServerHost() const
{
	const UWorld* World = GetGameInstance()->GetWorld();
	return GetSessionState() == ETrueP2PSessionState::Idle && World && World->GetNetMode() == NM_ListenServer;
}

FTrueP2PStatus UTrueP2PSubsystem::CheckMeasurementCaller() const
{
	if (GetSessionState() != ETrueP2PSessionState::Ready)
	{
		return FTrueP2PError::Make(ETrueP2PError::WrongState, GetLocalPeerId(), TEXT("Measurement needs the Ready state or a standard listen server."));
	}
	if (!IsRepresentative())
	{
		return FTrueP2PError::Make(ETrueP2PError::NotRepresentative, GetLocalPeerId());
	}
	return FTrueP2PStatus::Ok();
}

void UTrueP2PSubsystem::SendExternal(FTrueP2PPeerId PeerId, const TTrueP2PResult<TArray<uint8>>& Bytes)
{
	// 自分が作ったメッセージが規約に合わないのは、作り方の誤り。
	checkf(Bytes.IsOk(), TEXT("%s"), *Bytes.GetError().Description);
	const FTrueP2PStatus Sent = PeerId.IsValid() ? Protocol.SendToPeer(PeerId, Bytes.GetValue()) : Protocol.SendToAll(Bytes.GetValue());
	if (Sent.IsError())
	{
		ReportError(Sent.GetError());
	}
}

void UTrueP2PSubsystem::HandleMeasureMessage(FTrueP2PPeerId From, const FTrueP2PMessage& Message)
{
	// 計測の始まりと終わりは、代表ピアから届いたものだけに従う。
	if (From != GetRepresentativePeerId())
	{
		return;
	}
	if (const FTrueP2PMeasureStartMessage* Start = Message.TryGet<FTrueP2PMeasureStartMessage>())
	{
		BeginMeasurement(Start->RunId, Start->DurationSeconds);
		return;
	}
	const FTrueP2PMeasureStopMessage* Stop = Message.TryGet<FTrueP2PMeasureStopMessage>();
	if (Stop && Measurement && Measurement->GetRunId() == Stop->RunId)
	{
		EndMeasurement();
	}
}

void UTrueP2PSubsystem::StartStandardMeasurement(uint32 RunId, float DurationSeconds)
{
	// クライアントのRun on Serverが通るように、プローブのオーナーをそのピアのPlayerControllerにする。
	UWorld* World = GetGameInstance()->GetWorld();
	for (TActorIterator<APlayerController> It(World); It; ++It)
	{
		FActorSpawnParameters Params;
		Params.Owner = *It;
		ATrueP2PLatencyProbe* Probe = World->SpawnActor<ATrueP2PLatencyProbe>(Params);
		// 標準のListen Serverでは、エンジンのプレイヤーの番号で記録する。
		Probe->OwnerPeer = PlayerIdOf(*It);
		Probe->RunId = static_cast<int32>(RunId);
		Probe->DurationSeconds = DurationSeconds;
		Probe->bHostProbe = It->IsLocalController();
		StandardProbes.Add(Probe);
		if (It->IsLocalController())
		{
			BeginMeasurementWith(RunId, DurationSeconds, Probe->OwnerPeer, Probe, StandardModeName);
		}
	}
}

void UTrueP2PSubsystem::HandleStandardProbe(ATrueP2PLatencyProbe* Probe)
{
	const UWorld* World = Probe->GetWorld();
	const APlayerController* Local = World ? World->GetFirstPlayerController() : nullptr;
	const bool bMine = Local && Probe->GetOwner() == Local;
	const bool bNew = !Measurement || Measurement->GetRunId() != static_cast<uint32>(Probe->RunId);
	// 標準のListen Serverは、セッションの外で測る。
	if (GetSessionState() == ETrueP2PSessionState::Idle && bMine && bNew)
	{
		BeginMeasurementWith(static_cast<uint32>(Probe->RunId), Probe->DurationSeconds, Probe->OwnerPeer, Probe, StandardModeName);
	}
}

TArray<FString> UTrueP2PSubsystem::MakeMeasurementHeader(const FString& Mode, int32 LocalPeer) const
{
	TArray<FString> Header;
	const UWorld* World = GetGameInstance()->GetWorld();
	Header.Add(FString::Printf(TEXT("# mode=%s players=%d local=%d"), *Mode, MeasurementPeers().Num(), LocalPeer));
	Header.Add(FString::Printf(TEXT("# map=%s"), World ? *World->GetOutermost()->GetName() : TEXT("none")));
	Header.Add(FString::Printf(TEXT("# engine=%s protocol=%d"), *FEngineVersion::Current().ToString(), TrueP2P::ProtocolVersion));
#if DO_ENABLE_NET_TEST
	const UNetDriver* Driver = Host ? Host->GetNetDriver() : (World ? World->GetNetDriver() : nullptr);
	if (Driver)
	{
		const FPacketSimulationSettings& Simulation = Driver->PacketSimulationSettings;
		Header.Add(FString::Printf(TEXT("# pktlag=%d pktlagvariance=%d pktloss=%d"), Simulation.PktLag, Simulation.PktLagVariance, Simulation.PktLoss));
	}
#endif
	return Header;
}

void UTrueP2PSubsystem::BeginMeasurement(uint32 RunId, float DurationSeconds)
{
	UWorld* World = AttachedWorld.Get();
	if (!World)
	{
		return;
	}
	ATrueP2PLatencyProbe* Probe = World->SpawnActor<ATrueP2PLatencyProbe>();
	Probe->OwnerPeer = GetLocalPeerId().Value;
	BeginMeasurementWith(RunId, DurationSeconds, GetLocalPeerId().Value, Probe, StaticEnum<ETrueP2PNetMode>()->GetNameStringByValue(static_cast<int64>(GetNetMode())));
}

void UTrueP2PSubsystem::BeginMeasurementWith(uint32 RunId, float DurationSeconds, int32 LocalPeer, ATrueP2PLatencyProbe* Probe, const FString& Mode)
{
	if (Measurement)
	{
		EndMeasurement();
	}
	const FString File = FPaths::Combine(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()), TEXT("TrueP2P"), TEXT("Measure"), FString::Printf(TEXT("%s_%s_%d.csv"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), *Mode, LocalPeer));
	TFunction<double(double)> SharedClock = [WeakThis = TWeakObjectPtr<UTrueP2PSubsystem>(this)](double LocalSeconds) { return WeakThis.IsValid() ? WeakThis->GetMeasurementClock() : LocalSeconds; };
	Measurement = MakeUnique<FTrueP2PMeasurement>(RunId, NowSeconds() + DurationSeconds, LocalPeer, File, MakeMeasurementHeader(Mode, LocalPeer), MoveTemp(SharedClock));
	Measurement->SetProbe(Probe);
	NextMeasureSampleSeconds = NowSeconds() + SampleIntervalSeconds;
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_MEASURE step=start run=%u seconds=%.1f peer=%d mode=%s file=%s"), RunId, DurationSeconds, LocalPeer, *Mode, *File);
}

double UTrueP2PSubsystem::GetMeasurementClock() const
{
	// プラグインのセッションでは全ピアでそろえた時刻、標準のListen Serverではサーバーの時刻。
	const UWorld* World = GetGameInstance()->GetWorld();
	const AGameStateBase* State = World ? World->GetGameState() : nullptr;
	return GetSessionState() == ETrueP2PSessionState::Idle && State ? State->GetServerWorldTimeSeconds() : GetSharedTimeSeconds();
}

TArray<int32> UTrueP2PSubsystem::MeasurementPeers() const
{
	TArray<int32> Peers;
	if (GetSessionState() != ETrueP2PSessionState::Idle)
	{
		for (const FTrueP2PPeerId PeerId : GetPeers())
		{
			Peers.Add(PeerId.Value);
		}
		return Peers;
	}
	const UWorld* World = GetGameInstance()->GetWorld();
	const AGameStateBase* State = World ? World->GetGameState() : nullptr;
	for (const APlayerState* Player : State ? State->PlayerArray : TArray<TObjectPtr<APlayerState>>())
	{
		Peers.Add(Player->GetPlayerId());
	}
	return Peers;
}

void UTrueP2PSubsystem::TickMeasurement(double Now)
{
	if (!Measurement)
	{
		return;
	}
	const bool bSession = GetSessionState() != ETrueP2PSessionState::Idle;
	if (Measurement->IsOver(Now) || (bSession && GetSessionState() != ETrueP2PSessionState::Ready))
	{
		EndMeasurement();
		return;
	}
	ATrueP2PLatencyProbe* Probe = Measurement->GetProbe();
	if (!Probe || Now < NextMeasureSampleSeconds)
	{
		return;
	}
	NextMeasureSampleSeconds = Now + SampleIntervalSeconds;
	for (const int32 Peer : MeasurementPeers())
	{
		if (Peer != Measurement->GetLocalPeer())
		{
			Probe->StartPing(Measurement->NextSequence(), Peer);
			if (bSession)
			{
				SampleConnections(FTrueP2PPeerId{ Peer }, Now);
			}
		}
	}
	if (!bSession)
	{
		SampleStandardConnections(Now);
	}
	Probe->StartBump(Measurement->NextSequence());
}

void UTrueP2PSubsystem::RecordConnection(int32 Peer, const UNetConnection* Main, double InBytes, double OutBytes, double Now)
{
	Measurement->Record(TEXT("M3.Rtt"), Peer, Main->AvgLag * 1000.0, Now);
	Measurement->Record(TEXT("M3.Jitter"), Peer, Main->GetAverageJitterInMS(), Now);
	Measurement->Record(TEXT("M3.InLoss"), Peer, Main->GetInLossPercentage().GetAvgLossPercentage(), Now);
	Measurement->Record(TEXT("M3.OutLoss"), Peer, Main->GetOutLossPercentage().GetAvgLossPercentage(), Now);
	Measurement->Record(TEXT("M4.InBytes"), Peer, InBytes, Now);
	Measurement->Record(TEXT("M4.OutBytes"), Peer, OutBytes, Now);
}

void UTrueP2PSubsystem::SampleConnections(FTrueP2PPeerId PeerId, double Now)
{
	// M3とM4。そのピアとの接続は2本ある。往復時間は自分が接続した方で、量は2本の合計で見る。
	const ATrueP2PPeerBeaconClient* Outgoing = FindOutgoingBeacon(PeerId);
	const UNetConnection* Main = Outgoing ? Outgoing->GetNetConnection() : nullptr;
	if (!Main)
	{
		return;
	}
	double InBytes = 0.0;
	double OutBytes = 0.0;
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		const UNetConnection* Connection = Pair.Value && Pair.Value->PeerId == PeerId ? Pair.Value->GetNetConnection() : nullptr;
		InBytes += Connection ? Connection->InBytesPerSecond : 0;
		OutBytes += Connection ? Connection->OutBytesPerSecond : 0;
	}
	RecordConnection(PeerId.Value, Main, InBytes, OutBytes, Now);
}

void UTrueP2PSubsystem::SampleStandardConnections(double Now)
{
	// 標準のListen Serverでは、クライアントはホストへの1本だけ、ホストはクライアントごとの1本を持つ。
	const UWorld* World = GetGameInstance()->GetWorld();
	const UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
	if (!Driver)
	{
		return;
	}
	if (const UNetConnection* Server = Driver->ServerConnection)
	{
		int32 HostPeer = -1;
		for (TActorIterator<ATrueP2PLatencyProbe> It(World); It; ++It)
		{
			HostPeer = It->bHostProbe ? It->OwnerPeer : HostPeer;
		}
		RecordConnection(HostPeer, Server, Server->InBytesPerSecond, Server->OutBytesPerSecond, Now);
		return;
	}
	for (const UNetConnection* Client : Driver->ClientConnections)
	{
		const int32 Peer = PlayerIdOf(Client ? Client->PlayerController.Get() : nullptr);
		if (Client && Peer >= 0)
		{
			RecordConnection(Peer, Client, Client->InBytesPerSecond, Client->OutBytesPerSecond, Now);
		}
	}
}

void UTrueP2PSubsystem::EndMeasurement()
{
	if (!Measurement)
	{
		return;
	}
	TUniquePtr<FTrueP2PMeasurement> Finished = MoveTemp(Measurement);
	const TArray<FTrueP2PMeasurementResult> Results = Finished->Finish();
	ATrueP2PLatencyProbe* Own = Finished->GetProbe();
	if (Own && Own->HasAuthority())
	{
		Own->Destroy();
	}
	for (const TWeakObjectPtr<ATrueP2PLatencyProbe>& Probe : StandardProbes)
	{
		if (Probe.IsValid())
		{
			Probe->Destroy();
		}
	}
	StandardProbes.Reset();
	for (const FTrueP2PMeasurementResult& Result : Results)
	{
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_MEASURE step=summary run=%u peer=%d metric=%s other=%d count=%d median=%.3f p95=%.3f max=%.3f"), Finished->GetRunId(), Finished->GetLocalPeer(),
			*Result.Metric.ToString(), Result.PeerId, Result.Summary.Count, Result.Summary.MedianMs, Result.Summary.P95Ms, Result.Summary.MaxMs);
	}
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_MEASURE step=end run=%u peer=%d file=%s"), Finished->GetRunId(), Finished->GetLocalPeer(), *Finished->GetFilePath());
	OnMeasurementFinished.Broadcast(Results);
}
