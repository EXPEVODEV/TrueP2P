#include "TrueP2PPieAutoConnect.h"

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "TrueP2PEditorSettings.h"
#include "TrueP2PIpConnector.h"
#include "TrueP2PSettings.h"
#include "TrueP2PSubsystem.h"

FDelegateHandle FTrueP2PPieAutoConnect::PostPieStartedHandle;

void FTrueP2PPieAutoConnect::Register()
{
	PostPieStartedHandle = FEditorDelegates::PostPIEStarted.AddStatic(&FTrueP2PPieAutoConnect::HandlePostPieStarted);
}

void FTrueP2PPieAutoConnect::Unregister()
{
	FEditorDelegates::PostPIEStarted.Remove(PostPieStartedHandle);
}

void FTrueP2PPieAutoConnect::HandlePostPieStarted(bool bSimulating)
{
	if (!bSimulating)
	{
		ConnectPlayWindows();
	}
}

int32 FTrueP2PPieAutoConnect::ConnectPlayWindows()
{
	const UTrueP2PEditorSettings* Settings = GetDefault<UTrueP2PEditorSettings>();
	const ETrueP2PNetMode Mode = Settings->PlayNetMode;
	if (!GEngine || !Settings->bAutoConnectInPIE || Mode == ETrueP2PNetMode::Off)
	{
		return 0;
	}
	// PIE のウィンドウをインスタンス番号の順に並べる。番号は PIE ごとに0から振られる。PlayLevel.cpp の PIEInstanceCount。
	TArray<const FWorldContext*> Contexts;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE && Context.OwningGameInstance)
		{
			Contexts.Add(&Context);
		}
	}
	Contexts.Sort([](const FWorldContext& A, const FWorldContext& B) { return A.PIEInstance < B.PIEInstance; });
	const int32 BasePort = GetDefault<UTrueP2PSettings>()->IpBasePort;
	// 参加する側がつなぐポート。基準のポートが使用中だと番号0は次のポートで開くので、番号0が実際に開いたポートに合わせる。
	int32 EntrancePort = BasePort;
	int32 Connected = 0;
	for (int32 Index = 0; Index < Contexts.Num(); ++Index)
	{
		UGameInstance* GameInstance = Contexts[Index]->OwningGameInstance;
		UTrueP2PSubsystem* Subsystem = GameInstance->GetSubsystem<UTrueP2PSubsystem>();
		if (!Subsystem)
		{
			continue;
		}
		Subsystem->PreferredBasePort = BasePort + Index;
		const TScriptInterface<ITrueP2PConnector> Connector(NewObject<UTrueP2PIpConnector>(GameInstance));
		// 番号0が最初のピアとして始め、他のウィンドウがその参加先へ参加する。
		const bool bAccepted = Index == 0 ? Subsystem->StartSession(Mode, Connector)
			: Subsystem->JoinSession(Mode, Connector, FString::Printf(TEXT("127.0.0.1:%d"), EntrancePort));
		if (Index == 0 && (!bAccepted || Subsystem->ListenPort == INDEX_NONE))
		{
			// 番号0がリッスンを開けなかった。参加先が無いので、他のウィンドウはつながない。
			break;
		}
		EntrancePort = Index == 0 ? Subsystem->ListenPort : EntrancePort;
		Connected += bAccepted ? 1 : 0;
	}
	return Connected;
}
