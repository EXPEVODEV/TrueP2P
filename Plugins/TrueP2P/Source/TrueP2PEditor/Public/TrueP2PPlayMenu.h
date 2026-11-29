// Play メニューの Net Mode のサブメニューの差し替え。
#pragma once

#include "CoreMinimal.h"
#include "TrueP2PSessionTypes.h"

/** サブメニューの1行。エンジンの3つと、プラグインの1つ。 */
struct FTrueP2PPlayMenuEntry
{
	FText Label;
	FText ToolTip;
	/** エンジンの EPlayNetMode の値。プラグインの行では -1。 */
	int32 EngineNetMode = -1;
	/** プラグインの行のモード。エンジンの行では Off。 */
	ETrueP2PNetMode PluginMode = ETrueP2PNetMode::Off;
};

/**
 * エンジンのメニューの、同じセクションの同じ名前の項目を後から足すと、後の方で置き換わる仕組みを使う。ToolMenus.cpp の同じ名前の置き換え。
 * 差し替える先は、メニュー UnrealEd.PlayWorldCommands.PlayMenu のセクション LevelEditorPlayInWindowNetwork の項目 NetMode。
 */
class TRUEP2PEDITOR_API FTrueP2PPlayMenu
{
public:
	static const FName MenuName;
	static const FName SectionName;
	static const FName EntryName;

	/** メニューの拡張を登録する。エンジンがメニューを作るときに合わさる。 */
	static void Register();
	static void Unregister();

	/** 並べる行。上からエンジンの3つ、プラグインの1つ。 */
	static TArray<FTrueP2PPlayMenuEntry> GetEntries();

	/** その行を選ぶ。エンジンの行ならプラグインの側を Off に、プラグインの行ならエンジンの設定を Standalone にする。 */
	static void Select(const FTrueP2PPlayMenuEntry& Entry);

	/** その行にチェックを付けるか。プラグインの側が Off ならエンジンの設定に従う。 */
	static bool IsSelected(const FTrueP2PPlayMenuEntry& Entry);
};
