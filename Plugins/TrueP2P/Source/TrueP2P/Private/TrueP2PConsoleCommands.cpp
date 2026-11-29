// コンソールコマンド。テスト用のコマンドはShippingビルドに入れない。
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "TrueP2PLog.h"
#include "TrueP2PSubsystem.h"

namespace TrueP2P::Commands
{
	static UTrueP2PSubsystem* FindSubsystem(UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UTrueP2PSubsystem>() : nullptr;
	}

	static void Status(const TArray<FString>& Args, UWorld* World)
	{
		if (const UTrueP2PSubsystem* Subsystem = FindSubsystem(World))
		{
			UE_LOG(LogTrueP2P, Display, TEXT("%s"), *Subsystem->DescribeStatus());
		}
	}

	static void MeasureStart(const TArray<FString>& Args, UWorld* World)
	{
		UTrueP2PSubsystem* Subsystem = FindSubsystem(World);
		if (Subsystem && Args.Num() == 1 && Args[0].IsNumeric())
		{
			Subsystem->StartMeasurement(FCString::Atof(*Args[0]));
		}
	}

	static void MeasureStop(const TArray<FString>& Args, UWorld* World)
	{
		if (UTrueP2PSubsystem* Subsystem = FindSubsystem(World))
		{
			Subsystem->StopMeasurement();
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs MeasureStartCommand(TEXT("TrueP2P.Measure.Start"), TEXT("Starts a latency measurement on every peer. Usage: TrueP2P.Measure.Start <Seconds>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&MeasureStart));
	static FAutoConsoleCommandWithWorldAndArgs MeasureStopCommand(TEXT("TrueP2P.Measure.Stop"), TEXT("Stops the running latency measurement."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&MeasureStop));
	static FAutoConsoleCommandWithWorldAndArgs StatusCommand(TEXT("TrueP2P.Status"), TEXT("Prints the state, peers, representative, ping and loss per peer, and the ledger size."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Status));

#if !UE_BUILD_SHIPPING
	static void Disconnect(const TArray<FString>& Args, UWorld* World)
	{
		UTrueP2PSubsystem* Subsystem = FindSubsystem(World);
		if (Subsystem && Args.Num() == 1 && Args[0].IsNumeric())
		{
			Subsystem->DebugDisconnect(FTrueP2PPeerId{ FCString::Atoi(*Args[0]) });
		}
	}

	static void FakeViolation(const TArray<FString>& Args, UWorld* World)
	{
		UTrueP2PSubsystem* Subsystem = FindSubsystem(World);
		if (Subsystem && Args.Num() == 2 && Args[0].IsNumeric())
		{
			Subsystem->DebugFakeViolation(FTrueP2PPeerId{ FCString::Atoi(*Args[0]) }, FName(*Args[1]));
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs DisconnectCommand(TEXT("TrueP2P.Disconnect"), TEXT("Test only. Closes the links to one peer and does not reconnect. Usage: TrueP2P.Disconnect <PeerId>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Disconnect));
	static FAutoConsoleCommandWithWorldAndArgs FakeViolationCommand(TEXT("TrueP2P.FakeViolation"), TEXT("Test only. Reports one violation. Usage: TrueP2P.FakeViolation <PeerId> <Kind>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&FakeViolation));
#endif
}
