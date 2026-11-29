// エディタ設定。PIE の Net Mode のうちプラグイン側と、PIE での自動接続。
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TrueP2PSessionTypes.h"
#include "TrueP2PEditorSettings.generated.h"

UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "TrueP2P Editor"))
class TRUEP2PEDITOR_API UTrueP2PEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetContainerName() const override { return TEXT("Editor"); }
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** PIE の Net Mode のうち、プラグイン側。Off ならエンジンの設定に従う。Play メニューから切り替える。 */
	UPROPERTY(config, EditAnywhere, Category = "TrueP2P", meta = (ToolTip = "Play net mode added by TrueP2P. Off follows the engine play net mode."))
	ETrueP2PNetMode PlayNetMode = ETrueP2PNetMode::Off;

	/** PIE の開始時に、立ち上がったウィンドウどうしを自動で接続するか。オフにすると、ゲーム自身の接続処理を確かめられる。 */
	UPROPERTY(config, EditAnywhere, Category = "TrueP2P", meta = (ToolTip = "Connects the play windows to each other automatically when playing."))
	bool bAutoConnectInPIE = true;
};
