#include "TrueP2PLatencyProbe.h"

#include "Components/SceneComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Net/UnrealNetwork.h"
#include "TrueP2PMeasurement.h"
#include "TrueP2PSubsystem.h"

ATrueP2PLatencyProbe::ATrueP2PLatencyProbe(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bReplicates = true;
	// 距離で届かなくならないようにする。プローブは位置を持たない。
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ATrueP2PLatencyProbe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATrueP2PLatencyProbe, OwnerPeer);
	DOREPLIFETIME(ATrueP2PLatencyProbe, Counter);
	DOREPLIFETIME(ATrueP2PLatencyProbe, RunId);
	DOREPLIFETIME(ATrueP2PLatencyProbe, DurationSeconds);
	DOREPLIFETIME(ATrueP2PLatencyProbe, bHostProbe);
}

void ATrueP2PLatencyProbe::BeginPlay()
{
	Super::BeginPlay();
	// 標準のListen Serverのクライアントでは、自分のプローブが届いたときに計測を始める。
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UTrueP2PSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	if (Subsystem && !HasAuthority())
	{
		Subsystem->HandleStandardProbe(this);
	}
}

FTrueP2PMeasurement* ATrueP2PLatencyProbe::FindMeasurement() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UTrueP2PSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	return Subsystem ? Subsystem->GetActiveMeasurement() : nullptr;
}

void ATrueP2PLatencyProbe::StartPing(int32 Sequence, int32 TargetPeer)
{
	if (FTrueP2PMeasurement* Measurement = FindMeasurement())
	{
		Measurement->MarkPingSent(Sequence, TargetPeer, FPlatformTime::Seconds());
		ServerPing(Sequence, Measurement->GetLocalPeer(), TargetPeer, false, 0.0f);
	}
}

void ATrueP2PLatencyProbe::StartBump(int32 Sequence)
{
	if (FTrueP2PMeasurement* Measurement = FindMeasurement())
	{
		Measurement->MarkBumpSent(Sequence, FPlatformTime::Seconds());
		ServerBump(Sequence);
	}
}

void ATrueP2PLatencyProbe::ServerPing_Implementation(int32 Sequence, int32 FromPeer, int32 TargetPeer, bool bReturn, float HoldMs)
{
	MulticastPing(Sequence, FromPeer, TargetPeer, bReturn, HoldMs);
}

void ATrueP2PLatencyProbe::MulticastPing_Implementation(int32 Sequence, int32 FromPeer, int32 TargetPeer, bool bReturn, float HoldMs)
{
	FTrueP2PMeasurement* Measurement = FindMeasurement();
	ATrueP2PLatencyProbe* Own = Measurement ? Measurement->GetProbe() : nullptr;
	if (!Measurement || !Own || TargetPeer != Measurement->GetLocalPeer())
	{
		return;
	}
	if (bReturn)
	{
		Measurement->HandlePingReturned(Sequence, FromPeer, HoldMs, FPlatformTime::Seconds());
		return;
	}
	// 受けたらすぐ、自分のプローブで送り返す。受けてから送り返すまでの時間は、同じ呼び出しの中なので測らずに0とする。
	Own->ServerPing(Sequence, Measurement->GetLocalPeer(), FromPeer, true, 0.0f);
}

void ATrueP2PLatencyProbe::ServerBump_Implementation(int32 Sequence)
{
	Counter = Sequence;
	// オーナーのローカルではOnRepが呼ばれない。書き換えたその場で見えたことになる。Client to Clientでは依頼と同じフレーム。
	if (HasAuthority())
	{
		ReportCounter();
	}
}

void ATrueP2PLatencyProbe::OnRep_Counter()
{
	ReportCounter();
}

void ATrueP2PLatencyProbe::ReportCounter()
{
	FTrueP2PMeasurement* Measurement = FindMeasurement();
	if (Measurement && Measurement->GetProbe() == this)
	{
		Measurement->HandleCounterSeen(Counter, FPlatformTime::Seconds());
	}
}
