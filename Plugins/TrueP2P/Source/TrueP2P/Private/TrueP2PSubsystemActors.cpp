// Actorの結び付け、レプリカのLedger、GameState、マップに置いたActor、ビュー位置、離脱したピアのActor。
#include "Engine/ActorChannel.h"
#include "Engine/Level.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "OnlineBeaconClient.h"
#include "OnlineBeaconHostObject.h"
#include "TrueP2PAuthorityListener.h"
#include "TrueP2PLog.h"
#include "TrueP2PPeerBeaconClient.h"
#include "TrueP2PPeerBeaconHost.h"
#include "TrueP2PSettings.h"
#include "TrueP2PSubsystem.h"

void UTrueP2PSubsystem::HandleWorldInitializedActors(const FActorsInitializedParams& Params)
{
	// セッションに入ったままマップを開いたとき、代表ピアでないピアはBeginPlayの前にNetRoleを下げる。
	const bool bMine = Params.World && Params.World->GetGameInstance() == GetGameInstance();
	if (bMine && GetSessionState() == ETrueP2PSessionState::Traveling && !IsRepresentative())
	{
		DemotePlacedActors(Params.World);
	}
}

void UTrueP2PSubsystem::HandleActorSpawned(AActor* Actor)
{
	// レプリカは、スポーンの時点でNetRoleがSimulatedProxyになっている。自分がスポーンしたActorだけがAuthority。Actor.cppのAActor::PostSpawnInitialize。
	if (Host && GetSessionState() != ETrueP2PSessionState::Idle && ShouldBindAsOwner(Actor))
	{
		BindAsOwner(Actor);
	}
}

void UTrueP2PSubsystem::AttachToWorld(UWorld* World)
{
	if (AttachedWorld.Get() == World)
	{
		return;
	}
	if (UWorld* Previous = AttachedWorld.Get())
	{
		Previous->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
	}
	AttachedWorld = World;
	if (World)
	{
		ActorSpawnedHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UTrueP2PSubsystem::HandleActorSpawned));
	}
}

void UTrueP2PSubsystem::DemotePlacedActors(UWorld* World)
{
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		const bool bPlaced = Actor->IsNetStartupActor() && Actor->GetIsReplicated() && !Actor->IsA<AWorldSettings>() && IsReplicatedByPlugin(Actor);
		if (bPlaced && Actor->GetLocalRole() == ROLE_Authority)
		{
			// 相手のピアのNetRoleは、代表ピアから値が届いたときにエンジンが入れ替える。ここでは自分のNetRoleだけを下げる。
			Actor->SetRole(ROLE_SimulatedProxy);
		}
	}
}

bool UTrueP2PSubsystem::IsReplicatedByPlugin(const AActor* Actor) const
{
	return Actor && !Actor->ActorHasTag(OffTag);
}

bool UTrueP2PSubsystem::IsSharedActor(const AActor* Actor) const
{
	return Actor->IsA<AGameStateBase>() || Actor->IsNetStartupActor();
}

bool UTrueP2PSubsystem::ShouldBindAsOwner(const AActor* Actor) const
{
	if (!Actor || !Actor->GetIsReplicated() || Actor->GetLocalRole() != ROLE_Authority || !IsReplicatedByPlugin(Actor))
	{
		return false;
	}
	// Beaconと、複製しないActor。PlayerControllerとGameModeは全ピアのローカルにある。
	const bool bInfrastructure = Actor->IsA<APlayerController>() || Actor->IsA<AGameModeBase>() || Actor->IsA<AOnlineBeacon>()
		|| Actor->IsA<AOnlineBeaconHostObject>() || Actor->IsA<AWorldSettings>();
	// エンジンがゲームのNetDriver以外に決めたものは、その仕組みのもの。World Partitionのリプレイ用のActorは、リプレイのNetDriverでしか複製できない。
	const bool bOtherDriver = Actor->GetNetDriverName() != NAME_GameNetDriver;
	if (bInfrastructure || bOtherDriver || Ledger.Find(Actor))
	{
		return false;
	}
	return !IsSharedActor(Actor) || IsRepresentative();
}

void UTrueP2PSubsystem::BindAsOwner(AActor* Actor)
{
	if (Actor->GetNetDriverName() == Host->GetNetDriverName())
	{
		return;
	}
	Actor->SetNetDriverName(Host->GetNetDriverName());
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_BIND actor=%s owner=%d"), *Actor->GetName(), GetLocalPeerId().Value);
}

void UTrueP2PSubsystem::BindOwnedActors()
{
	UWorld* World = AttachedWorld.Get();
	if (!World || !Host)
	{
		return;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (ShouldBindAsOwner(*It))
		{
			BindAsOwner(*It);
		}
	}
}

bool UTrueP2PSubsystem::ShouldKeepReplica(const AActor* Actor, const UNetConnection* ClosingConnection) const
{
	const FTrueP2PLedgerEntry* Entry = Ledger.Find(Actor);
	if (!Entry)
	{
		// 引き継いで自分がオーナーになったActorは、Ledgerから外してある。離脱したピアとの古い接続を後で片付けるとき、その接続のチャネルが
		// 閉じてこの判定に来る。ここで破棄すると、引き継いだActorやGameStateが離脱の約1分後に消える。
		return Actor && Actor->HasAuthority();
	}
	// 受信の外なら、接続そのものの後始末。受信の中でも、今のオーナーでないピアが閉じたなら、離脱したピアの古い通知。
	return !ClosingConnection || FindPeerOfDriver(ClosingConnection->Driver) != Entry->OwnerPeerId;
}

void UTrueP2PSubsystem::HandleReplicaOpened(UNetDriver* Driver, UActorChannel* Channel, AActor* Actor)
{
	// セッションを離脱した後、閉じるのを待つ間に届いたレプリカは扱わない。ローカルのGameStateを破棄しないため。
	if (GetSessionState() == ETrueP2PSessionState::Idle)
	{
		return;
	}
	// 届いたレプリカを、届いた接続のNetDriverへ結び付ける。Run on ServerはこのNetDriverでオーナーへ送る。
	Actor->SetNetDriverName(Driver->NetDriverName);
	FTrueP2PLedgerEntry Entry;
	Entry.OwnerPeerId = FindPeerOfDriver(Driver);
	Entry.OwnerNetGuid = Channel->ActorNetGUID.ObjectId;
	Entry.bShared = IsSharedActor(Actor);
	// オーナーへの接続が再接続されると、オーナーは同じActorを同じ番号で送り直し、ローカルには新しいレプリカができる。前の接続のレプリカは値が届かないまま残る。
	// 同じオーナーの同じ番号のレプリカがLedgerにあれば古いレプリカなので、新しいレプリカに置き換えて破棄する。そのままだとGameStateが2つになり、画面が古い方を読み続ける。
	AActor* Previous = Entry.OwnerPeerId.IsValid() ? Ledger.FindByGuid(Entry.OwnerPeerId, Entry.OwnerNetGuid) : nullptr;
	Previous = Previous != Actor ? Previous : nullptr;
	const FString PreviousName = Previous ? Previous->GetName() : FString();
	Ledger.Add(Actor, Entry);
	UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_BIND actor=%s owner=%d guid=%llu replaced=%s"), *Actor->GetName(), Entry.OwnerPeerId.Value, Entry.OwnerNetGuid, Previous ? *PreviousName : TEXT("none"));
	if (Previous)
	{
		RemoveStaleReplica(*Previous, *Actor);
	}
	if (Actor->IsA<AGameStateBase>())
	{
		ReplaceLocalGameState(Actor);
	}
}

void UTrueP2PSubsystem::RemoveStaleReplica(AActor& Previous, AActor& Replacement)
{
	Ledger.Remove(&Previous);
	// GameStateなら、GameModeとWorldの参照を新しいレプリカへ付け替えてから破棄する。新しいレプリカは初期化でWorldのGameStateになっている。
	if (AGameStateBase* OldState = Cast<AGameStateBase>(&Previous))
	{
		AGameStateBase* NewState = Cast<AGameStateBase>(&Replacement);
		UWorld* World = Previous.GetWorld();
		AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
		if (GameMode && GameMode->GameState == OldState)
		{
			GameMode->GameState = NewState;
		}
		if (World && World->GetGameState() == OldState)
		{
			World->SetGameState(NewState);
		}
	}
	Previous.Destroy(true);
}

void UTrueP2PSubsystem::ReplaceLocalGameState(AActor* Replica)
{
	// レプリカの初期化でWorld->SetGameStateが呼ばれ、レプリカがWorldのGameStateになる。GameStateBase.cppのPostInitializeComponents。
	// ローカルで作ったGameStateは、GameModeの参照をレプリカへ付け替えてから破棄する。
	UWorld* World = Replica->GetWorld();
	AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	AGameStateBase* ReplicaState = Cast<AGameStateBase>(Replica);
	AGameStateBase* LocalState = GameMode ? GameMode->GameState.Get() : nullptr;
	if (GameMode && LocalState && LocalState != ReplicaState && !Ledger.Find(LocalState))
	{
		GameMode->GameState = ReplicaState;
		World->SetGameState(ReplicaState);
		LocalState->Destroy();
	}
}

void UTrueP2PSubsystem::SendViewLocation()
{
	// 自分のビュー位置を、接続した全ピアへ通知する。相手のピアのリッスンは、自分への接続のビュー位置をそこへ動かす。
	const UWorld* World = AttachedWorld.Get();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Controller || GetSessionState() == ETrueP2PSessionState::Idle)
	{
		return;
	}
	FVector Location;
	FRotator Rotation;
	Controller->GetPlayerViewPoint(Location, Rotation);
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		if (Pair.Value && !Pair.Value->bHostSide)
		{
			Pair.Value->ServerViewLocation(Location);
		}
	}
}

void UTrueP2PSubsystem::HandleOrphans()
{
	// オーナーのピアがセッションに居ないレプリカを片付ける。共有のActorと引き継ぐ設定のActorは代表ピアが引き継ぎ、ほかは破棄する。
	const TArray<FTrueP2PPeerId> Joined = GetPeers();
	const UTrueP2PSettings* Settings = GetDefault<UTrueP2PSettings>();
	TMap<FTrueP2PPeerId, TArray<AActor*>> TakeOver;
	TArray<AActor*> Destroying;
	for (const FTrueP2PPeerId Owner : Ledger.GetOwners())
	{
		if (!Owner.IsValid() || Joined.Contains(Owner))
		{
			continue;
		}
		for (AActor* Actor : Ledger.GetActorsOf(Owner))
		{
			const bool bKeep = Ledger.Find(Actor)->bShared || Settings->GetDepartedActorPolicyFor(Actor->GetClass()) == ETrueP2PDepartedActorPolicy::RepresentativeTakesOver;
			if (!bKeep)
			{
				Destroying.Add(Actor);
			}
			else if (IsRepresentative())
			{
				TakeOver.FindOrAdd(Owner).Add(Actor);
			}
		}
	}
	for (AActor* Actor : Destroying)
	{
		Ledger.Remove(Actor);
		Actor->Destroy(true);
	}
	for (const TPair<FTrueP2PPeerId, TArray<AActor*>>& Pair : TakeOver)
	{
		TakeOverActors(Pair.Value, Pair.Key);
	}
}

void UTrueP2PSubsystem::TakeOverActors(const TArray<AActor*>& Actors, FTrueP2PPeerId PreviousOwner)
{
	// 新しいオーナーの手順。実行中にスポーンしたActorは、マッピングの返事が全ピアからそろってから複製を始める。
	UNetDriver* HostDriver = Host ? Host->GetNetDriver() : nullptr;
	if (!HostDriver)
	{
		return;
	}
	TArray<FTrueP2PHandoverEntry> Entries;
	for (AActor* Actor : Actors)
	{
		const uint64 PreviousGuid = Ledger.Find(Actor)->OwnerNetGuid;
		Ledger.Remove(Actor);
		Actor->SetRole(ROLE_Authority);
		// NetRoleがAuthorityのときに呼ぶと、相手のピアのNetRoleがSimulatedProxyになる。Actor.cppのAActor::SetReplicates。
		Actor->SetReplicates(true);
		UE_LOG(LogTrueP2P, Display, TEXT("TRUEP2P_HANDOVER actor=%s previous=%d new=%d"), *Actor->GetName(), PreviousOwner.Value, GetLocalPeerId().Value);
		if (Actor->IsNetStartupActor())
		{
			// マップに置いたActorは、全ピアのローカルで名前が同じ。マッピングは要らない。
			BindAsOwner(Actor);
		}
		else
		{
			const FNetworkGUID NewGuid = HostDriver->GuidCache->GetOrAssignNetGUID(Actor);
			Entries.Add({ PreviousGuid, NewGuid.ObjectId });
			PendingBinds.Add(Actor);
		}
		NotifyAuthorityChanged(Actor);
	}
	SendHandoverMap(PreviousOwner, Entries);
	FinishPendingBinds();
}

void UTrueP2PSubsystem::NotifyAuthorityChanged(AActor* Actor)
{
	if (Actor->GetClass()->ImplementsInterface(UTrueP2PAuthorityListener::StaticClass()))
	{
		ITrueP2PAuthorityListener::Execute_OnAuthorityChanged(Actor, true);
	}
}

void UTrueP2PSubsystem::HandleLevelAdded(ULevel* Level, UWorld* World)
{
	if (World != AttachedWorld.Get() || !Level || Level->IsPersistentLevel() || GetSessionState() == ETrueP2PSessionState::Idle)
	{
		return;
	}
	for (const FTrueP2PPeerId PeerId : GetPeers())
	{
		SendLevelVisibility(PeerId, Level, true);
	}
	// 相手のピアが先に読み込んでいたLevel。相手のピアから届いた見え方を、今ここで相手のピアの接続に入れる。
	const FString Name = UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName());
	for (const TPair<FTrueP2PPeerId, TSet<FString>>& Pair : RemoteVisibleLevels)
	{
		if (Pair.Value.Contains(Name))
		{
			ApplyLevelVisibility(Pair.Key, Level, true);
		}
	}
	ProcessOutput();
}

void UTrueP2PSubsystem::HandleLevelRemoved(ULevel* Level, UWorld* World)
{
	// Worldを片付けている間は、区画が次々に外れる。接続ももう閉じているので通知しない。
	if (World != AttachedWorld.Get() || !Level || Level->IsPersistentLevel() || GetSessionState() == ETrueP2PSessionState::Idle || World->bIsTearingDown)
	{
		return;
	}
	for (const FTrueP2PPeerId PeerId : GetPeers())
	{
		SendLevelVisibility(PeerId, Level, false);
	}
	ProcessOutput();
}

void UTrueP2PSubsystem::SendLevelVisibility(FTrueP2PPeerId PeerId, const ULevel* Level, bool bVisible)
{
	if (PeerId == GetLocalPeerId())
	{
		return;
	}
	// PIEのプレフィックスは画面ごとに違う。除いて送り、受けた側がローカルのLevelと突き合わせる。
	const TTrueP2PResult<TArray<uint8>> Bytes = TrueP2P::EncodeMessage(FTrueP2PLevelVisibilityMessage{ UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()), bVisible });
	if (Bytes.IsError())
	{
		ReportError(Bytes.GetError());
		return;
	}
	// 接続が無い相手のピアには送らない。再接続したときに、見えているLevelを全部送り直す。SendVisibleLevels。
	const FTrueP2PStatus Sent = Protocol.SendToPeer(PeerId, Bytes.GetValue());
	if (Sent.IsError() && Sent.GetError().Code != ETrueP2PError::PeerTimeout)
	{
		ReportError(Sent.GetError());
	}
}

void UTrueP2PSubsystem::SendVisibleLevels(FTrueP2PPeerId PeerId)
{
	// Beaconの接続は、永続Levelしか見えていると登録しない。読み込んだサブLevelを相手のピアへ通知する。
	const UWorld* World = AttachedWorld.Get();
	if (!World)
	{
		return;
	}
	for (const ULevel* Level : World->GetLevels())
	{
		if (Level && !Level->IsPersistentLevel() && Level->bIsVisible)
		{
			SendLevelVisibility(PeerId, Level, true);
		}
	}
}

void UTrueP2PSubsystem::HandleLevelVisibility(FTrueP2PPeerId From, const FTrueP2PLevelVisibilityMessage& Message)
{
	// 覚えておく。World Partitionの区画は、画面ごとに自分の周りだけを読み込むので、相手のピアが見えている区画をローカルではまだ読み込んでいないことがある。
	// そのときは今は入れず、ローカルで読み込んだときに入れる。
	const FString Name = UWorld::RemovePIEPrefix(Message.PackageName);
	TSet<FString>& Visible = RemoteVisibleLevels.FindOrAdd(From);
	if (Message.bVisible)
	{
		Visible.Add(Name);
	}
	else
	{
		Visible.Remove(Name);
	}
	const UWorld* World = AttachedWorld.Get();
	for (const ULevel* Level : World ? World->GetLevels() : TArray<ULevel*>())
	{
		if (Level && !Level->IsPersistentLevel() && UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName()) == Name)
		{
			ApplyLevelVisibility(From, Level, Message.bVisible);
		}
	}
}

UNetConnection* UTrueP2PSubsystem::FindIncomingConnection(FTrueP2PPeerId From) const
{
	// 送り主から自分への接続でなく、送り主が自分へ接続してきた接続。自分のActorはその接続で送り主へ届く。
	for (const TPair<int32, TObjectPtr<ATrueP2PPeerBeaconClient>>& Pair : Links)
	{
		if (Pair.Value && Pair.Value->bHostSide && Pair.Value->PeerId == From && Pair.Value->GetNetConnection())
		{
			return Pair.Value->GetNetConnection();
		}
	}
	return nullptr;
}

void UTrueP2PSubsystem::ApplyLevelVisibility(FTrueP2PPeerId From, const ULevel* Level, bool bVisible)
{
	UNetConnection* Connection = FindIncomingConnection(From);
	if (!Connection)
	{
		return;
	}
	// ローカルのLevelの名前で入れる。エンジンはこの名前のものが読み込まれているかを確かめる。PlayerController.cppのServerUpdateLevelVisibility。
	FUpdateLevelVisibilityLevelInfo Info;
	Info.PackageName = Level->GetOutermost()->GetFName();
	Info.FileName = Info.PackageName;
	Info.bIsVisible = bVisible;
	Info.bSkipCloseOnError = true;
	Connection->UpdateLevelVisibility(Info);
}
