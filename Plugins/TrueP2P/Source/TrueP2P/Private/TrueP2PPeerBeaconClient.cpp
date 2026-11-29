#include "TrueP2PPeerBeaconClient.h"

#include "Components/SceneComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TrueP2PLog.h"
#include "TrueP2PSettings.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::Beacon
{
	static UTrueP2PSubsystem* FindSubsystem(const AActor* Actor)
	{
		const UWorld* World = Actor->GetWorld();
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	}
}

ATrueP2PPeerBeaconClient::ATrueP2PPeerBeaconClient(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	const UTrueP2PSettings* Settings = GetDefault<UTrueP2PSettings>();
	BeaconConnectionInitialTimeout = Settings->JoinTimeoutSeconds;
	BeaconConnectionTimeout = Settings->JoinTimeoutSeconds;
	// リッスン側のインスタンスがこの接続のビュー位置になる。位置を持たせるためにルートコンポーネントを付ける。NetDriver.cppのServerReplicateActors_PrepConnections。
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("ViewPoint"));
}

void ATrueP2PPeerBeaconClient::OnConnected()
{
	if (UTrueP2PSubsystem* Subsystem = TrueP2P::Beacon::FindSubsystem(this))
	{
		Subsystem->HandleOutgoingConnected(this);
	}
}

void ATrueP2PPeerBeaconClient::OnFailure()
{
	if (UTrueP2PSubsystem* Subsystem = TrueP2P::Beacon::FindSubsystem(this))
	{
		Subsystem->HandleOutgoingFailed(this);
	}
	Super::OnFailure();
}

void ATrueP2PPeerBeaconClient::SendControl(const TArray<uint8>& Bytes)
{
	// リッスン側のインスタンスなら相手のピアは接続する側。自分が作った接続する側なら相手のピアはリッスン側。
	if (bHostSide)
	{
		ClientControl(Bytes);
		return;
	}
	ServerControl(Bytes);
}

void ATrueP2PPeerBeaconClient::ServerControl_Implementation(const TArray<uint8>& Bytes)
{
	if (UTrueP2PSubsystem* Subsystem = TrueP2P::Beacon::FindSubsystem(this))
	{
		Subsystem->HandleControlBytes(this, Bytes);
	}
}

void ATrueP2PPeerBeaconClient::ClientControl_Implementation(const TArray<uint8>& Bytes)
{
	if (UTrueP2PSubsystem* Subsystem = TrueP2P::Beacon::FindSubsystem(this))
	{
		Subsystem->HandleControlBytes(this, Bytes);
	}
}

void ATrueP2PPeerBeaconClient::ServerViewLocation_Implementation(FVector Location)
{
	UE_CLOG(FVector::DistSquared(GetActorLocation(), Location) > 10000.0, LogTrueP2P, Verbose, TEXT("view moved link=%d peer=%d x=%.0f y=%.0f"), LinkId, PeerId.Value, Location.X, Location.Y);
	SetActorLocation(Location);
}
