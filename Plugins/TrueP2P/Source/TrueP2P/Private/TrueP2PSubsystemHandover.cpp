// オーナーの引き継ぎのマッピングと、マップ移動。
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "TrueP2PLog.h"
#include "TrueP2PPeerBeaconClient.h"
#include "TrueP2PPeerBeaconHost.h"
#include "TrueP2PSettings.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::SubsystemHandover
{
	/** マップを開く前に、移動の通知が全ピアへ出ていくのを待つ時間。開くと接続が全部破棄される。 */
	constexpr double TravelFlushSeconds = 1.0;
}

using namespace TrueP2P::SubsystemHandover;

void UTrueP2PSubsystem::HandleExternalMessage(const FTrueP2PProtocolEvent& Event)
{
	const TTrueP2PResult<FTrueP2PMessage> Decoded = TrueP2P::DecodeMessage(Event.Bytes, Event.PeerId);
	if (Decoded.IsError())
	{
		ReportError(Decoded.GetError());
		return;
	}
	if (const FTrueP2PHandoverMapMessage* Map = Decoded.GetValue().TryGet<FTrueP2PHandoverMapMessage>())
	{
		HandleHandoverMap(Event.PeerId, *Map);
		return;
	}
	if (Decoded.GetValue().IsType<FTrueP2PHandoverAckMessage>())
	{
		HandleHandoverAck(Event.PeerId);
		return;
	}
	if (const FTrueP2PLevelVisibilityMessage* Level = Decoded.GetValue().TryGet<FTrueP2PLevelVisibilityMessage>())
	{
		HandleLevelVisibility(Event.PeerId, *Level);
		return;
	}
	if (Decoded.GetValue().IsType<FTrueP2PMeasureStartMessage>() || Decoded.GetValue().IsType<FTrueP2PMeasureStopMessage>())
	{
		HandleMeasureMessage(Event.PeerId, Decoded.GetValue());
	}
}

void UTrueP2PSubsystem::SendHandoverMap(FTrueP2PPeerId PreviousOwner, const TArray<FTrueP2PHandoverEntry>& Entries)
{
	for (int32 Start = 0; Start < Entries.Num(); Start += TrueP2P::MaxHandoverEntries)
	{
		FTrueP2PHandoverMapMessage Message;
		Message.PreviousOwner = PreviousOwner;
		Message.Entries.Append(&Entries[Start], FMath::Min(TrueP2P::MaxHandoverEntries, Entries.Num() - Start));
		const TTrueP2PResult<TArray<uint8>> Bytes = TrueP2P::EncodeMessage(Message);
		// 自分が作ったメッセージが規約に合わないのは、作り方の誤り。
		checkf(Bytes.IsOk(), TEXT("%s"), *Bytes.GetError().Description);
		const FTrueP2PStatus Sent = Protocol.SendToAll(Bytes.GetValue());
		if (Sent.IsError())
		{
			ReportError(Sent.GetError());
		}
		for (const FTrueP2PPeerId PeerId : GetPeers())
		{
			if (PeerId != GetLocalPeerId())
			{
				PendingHandoverAcks.FindOrAdd(PeerId) += 1;
			}
		}
	}
	HandoverDeadlineSeconds = NowSeconds() + GetDefault<UTrueP2PSettings>()->PeerTimeoutSeconds;
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleHandoverMap(FTrueP2PPeerId From, const FTrueP2PHandoverMapMessage& Map)
{
	// 新しいオーナーへの接続のNetGUIDのレジストリに、新しいNetGUIDとローカルのレプリカを登録する。届いたチャネルがローカルのレプリカに結び付く。
	const ATrueP2PPeerBeaconClient* Beacon = FindOutgoingBeacon(From);
	UNetDriver* Driver = Beacon ? Beacon->GetNetDriver() : nullptr;
	for (const FTrueP2PHandoverEntry& Entry : Map.Entries)
	{
		AActor* Actor = Driver ? Ledger.FindByGuid(Map.PreviousOwner, Entry.PreviousNetGuid) : nullptr;
		if (!Actor)
		{
			continue;
		}
		FNetworkGUID NewGuid;
		NewGuid.ObjectId = Entry.NewNetGuid;
		Driver->GuidCache->RegisterNetGUID_Client(NewGuid, Actor);
		FTrueP2PLedgerEntry* LedgerEntry = Ledger.Find(Actor);
		LedgerEntry->OwnerPeerId = From;
		LedgerEntry->OwnerNetGuid = Entry.NewNetGuid;
		Actor->SetNetDriverName(Driver->NetDriverName);
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_HANDOVER actor=%s previous=%d new=%d guid=%llu"), *Actor->GetName(), Map.PreviousOwner.Value, From.Value, Entry.NewNetGuid);
	}
	const TTrueP2PResult<TArray<uint8>> Bytes = TrueP2P::EncodeMessage(FTrueP2PHandoverAckMessage{ Map.PreviousOwner });
	checkf(Bytes.IsOk(), TEXT("%s"), *Bytes.GetError().Description);
	const FTrueP2PStatus Sent = Protocol.SendToPeer(From, Bytes.GetValue());
	if (Sent.IsError())
	{
		ReportError(Sent.GetError());
	}
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleHandoverAck(FTrueP2PPeerId From)
{
	if (int32* Remaining = PendingHandoverAcks.Find(From))
	{
		*Remaining -= 1;
		if (*Remaining <= 0)
		{
			PendingHandoverAcks.Remove(From);
		}
	}
	FinishPendingBinds();
}

void UTrueP2PSubsystem::TickHandover(double Now)
{
	if (PendingHandoverAcks.Num() == 0)
	{
		return;
	}
	// 返事を待つ間に離脱したピアは待たない。時間を過ぎたら、返事の無いピアを飛ばして複製を始める。
	const TArray<FTrueP2PPeerId> Joined = GetPeers();
	for (auto It = PendingHandoverAcks.CreateIterator(); It; ++It)
	{
		const bool bExpired = Now > HandoverDeadlineSeconds;
		if (bExpired && Joined.Contains(It.Key()))
		{
			ReportError(FTrueP2PError::Make(ETrueP2PError::HandoverFailed, It.Key(), TEXT("No HandoverAck.")));
		}
		if (bExpired || !Joined.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	FinishPendingBinds();
}

void UTrueP2PSubsystem::FinishPendingBinds()
{
	if (PendingHandoverAcks.Num() > 0 || !Host)
	{
		return;
	}
	for (const TWeakObjectPtr<AActor>& Actor : PendingBinds)
	{
		if (Actor.IsValid())
		{
			BindAsOwner(Actor.Get());
		}
	}
	PendingBinds.Reset();
}

void UTrueP2PSubsystem::StartTravel(const FString& Map, const FString& Options)
{
	bTravelPending = true;
	TravelAtSeconds = NowSeconds() + TravelFlushSeconds;
	TravelMap = Map;
	TravelOptions = Options;
	// 移るまでの間、古いリッスンは新しい接続を断る。先に移り終えたピアがここへ接続すると、このリッスンはすぐ破棄され、相手のピアは5秒待ってから切れる。
	// 断ったハンドシェイクには返事をしないので、相手のピアは1秒ごとに再送し、同じポートで開き直した新しいリッスンに接続する。
	if (Host)
	{
		Host->PauseBeaconRequests(true);
	}
}

void UTrueP2PSubsystem::TickTravel(double Now)
{
	if (!bTravelPending || Now < TravelAtSeconds)
	{
		return;
	}
	bTravelPending = false;
	UWorld* World = GetGameInstance()->GetWorld();
	const bool bMissing = TravelMap.StartsWith(TEXT("/")) && !FPackageName::DoesPackageExist(TravelMap);
	if (!World || bMissing)
	{
		ReportError(FTrueP2PError::Make(ETrueP2PError::TravelFailed, GetLocalPeerId(), TravelMap));
		LeaveSession();
		return;
	}
	// マップを移ると、エンジンはWorldのNetDriverを全部破棄する。先にBeaconを片付け、古いWorldのActorを持ち越さない。
	EndMeasurement();
	DestroyTransport();
	Ledger.Reset();
	PendingBinds.Reset();
	PendingHandoverAcks.Reset();
	// 移った先のマップのLevelは、相手のピアが改めて通知してくる。
	RemoteVisibleLevels.Reset();
	AttachToWorld(nullptr);
	UGameplayStatics::OpenLevel(World, FName(*TravelMap), true, TravelOptions);
}

void UTrueP2PSubsystem::HandlePostLoadMap(UWorld* World)
{
	if (!World || World->GetGameInstance() != GetGameInstance() || GetSessionState() != ETrueP2PSessionState::Traveling)
	{
		return;
	}
	AttachToWorld(World);
	OpenListen();
	Protocol.HandleMapOpened(NowSeconds());
	ProcessOutput();
}
