// 複製の切り替え。詳細パネルの Replicates の行の右端に、TrueP2P Replication の切り替えを足す。
#pragma once

#include "CoreMinimal.h"

struct FOnGenerateGlobalRowExtensionArgs;
struct FPropertyRowExtensionButton;

/**
 * 保存の仕方は Actor のタグ。タグ TrueP2P.Off があればオフ。クラスのデフォルトにも個別の Actor にも持てる。
 * 行の追加は、詳細パネルの全部の行に対する拡張のデリゲートを使う。PropertyEditorModule.h の GetGlobalRowExtensionDelegate。
 */
class TRUEP2PEDITOR_API FTrueP2PReplicationToggle
{
public:
	static void Register();
	static void Unregister();

	/** オンか。タグが無ければオン。Actor でなければ false。 */
	static bool IsEnabled(const UObject* Object);

	/** オンまたはオフに設定する。Blueprint のクラスのデフォルトなら、Blueprint に変更済みのマークを付ける。 */
	static void SetEnabled(const TArray<UObject*>& Objects, bool bEnabled);

private:
	static void HandleRowExtension(const FOnGenerateGlobalRowExtensionArgs& Args, TArray<FPropertyRowExtensionButton>& OutExtensions);
	static FDelegateHandle RowExtensionHandle;
};
