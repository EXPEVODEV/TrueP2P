#include "TrueP2PPlayMenu.h"

#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "ToolMenus.h"
#include "TrueP2PEditorSettings.h"

#define LOCTEXT_NAMESPACE "TrueP2PPlayMenu" // TRUEP2P-ALLOW: 6.name UEのローカライズの仕組みが決めた名前

const FName FTrueP2PPlayMenu::MenuName(TEXT("UnrealEd.PlayWorldCommands.PlayMenu"));
const FName FTrueP2PPlayMenu::SectionName(TEXT("LevelEditorPlayInWindowNetwork"));
const FName FTrueP2PPlayMenu::EntryName(TEXT("NetMode"));

namespace TrueP2P::PlayMenu
{
	/** メニュー拡張のオーナーの名前。外すときに使う。 */
	const FName Owner(TEXT("TrueP2PPlayMenu"));

	static void BuildSubMenu(FMenuBuilder& Builder)
	{
		for (const FTrueP2PPlayMenuEntry& Entry : FTrueP2PPlayMenu::GetEntries())
		{
			FUIAction Action(FExecuteAction::CreateLambda([Entry]() { FTrueP2PPlayMenu::Select(Entry); }), FCanExecuteAction(), FIsActionChecked::CreateLambda([Entry]() { return FTrueP2PPlayMenu::IsSelected(Entry); }));
			Builder.AddMenuEntry(Entry.Label, Entry.ToolTip, FSlateIcon(), Action, NAME_None, EUserInterfaceActionType::RadioButton);
		}
	}

	static void ReplaceNetMode(UToolMenu* Menu)
	{
		// 渡されるのは空の一時メニュー。ここで足したセクションは、組み立てのときに同じ名前のセクションへ混ぜられる。
		// 位置をエンジンのセクションの後ろにすると、エンジンのセクションが入るまで待って混ぜられ、同じ名前の項目があとから入って勝つ。
		FToolMenuSection& Section = Menu->AddSection(FTrueP2PPlayMenu::SectionName, TAttribute<FText>(), FToolMenuInsert(FTrueP2PPlayMenu::SectionName, EToolMenuInsertType::After));
		Section.AddSubMenu(FTrueP2PPlayMenu::EntryName, LOCTEXT("NetMode", "Net Mode"),
			LOCTEXT("NetModeTip", "Which network mode should the clients launch in? TrueP2P adds Client to Client."),
			FNewMenuDelegate::CreateStatic(&BuildSubMenu), false);
	}

	static void ExtendMenu()
	{
		FToolMenuOwnerScoped OwnerScope(Owner);
		// エンジンは、このメニューを最初に開いたときに登録し、そのとき自分の Net Mode の項目を足す。先に足した項目はそこでオーバーライドされる。
		// そこで、メニューを組み立てるたびに、エンジンのセクションのあとから差し替えの項目を入れる。
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(FTrueP2PPlayMenu::MenuName);
		Menu->AddDynamicSection(TEXT("TrueP2PNetMode"), FNewToolMenuDelegate::CreateStatic(&ReplaceNetMode));
	}
}

void FTrueP2PPlayMenu::Register()
{
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&TrueP2P::PlayMenu::ExtendMenu));
}

void FTrueP2PPlayMenu::Unregister()
{
	if (UToolMenus* Menus = UToolMenus::TryGet())
	{
		Menus->UnregisterOwnerByName(TrueP2P::PlayMenu::Owner);
	}
}

TArray<FTrueP2PPlayMenuEntry> FTrueP2PPlayMenu::GetEntries()
{
	TArray<FTrueP2PPlayMenuEntry> Entries;
	// エンジンの3つは、エンジンのサブメニューと同じく列挙型から作る。DebuggerCommands.cpp の Net Mode のサブメニュー。
	const UEnum* PlayNetModeEnum = StaticEnum<EPlayNetMode>();
	for (int32 Index = 0; Index < PlayNetModeEnum->NumEnums() - 1; ++Index)
	{
		if (!PlayNetModeEnum->HasMetaData(TEXT("Hidden"), Index))
		{
			FTrueP2PPlayMenuEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Label = PlayNetModeEnum->GetDisplayNameTextByIndex(Index);
			Entry.ToolTip = PlayNetModeEnum->GetToolTipTextByIndex(Index);
			Entry.EngineNetMode = static_cast<int32>(PlayNetModeEnum->GetValueByIndex(Index));
		}
	}
	FTrueP2PPlayMenuEntry& ClientToClient = Entries.AddDefaulted_GetRef();
	ClientToClient.Label = LOCTEXT("ClientToClient", "Play As Client to Client");
	ClientToClient.ToolTip = LOCTEXT("ClientToClientTip", "Every window owns its own actors and connects to every other window. Added by TrueP2P.");
	ClientToClient.PluginMode = ETrueP2PNetMode::ClientToClient;
	return Entries;
}

void FTrueP2PPlayMenu::Select(const FTrueP2PPlayMenuEntry& Entry)
{
	ULevelEditorPlaySettings* PlaySettings = GetMutableDefault<ULevelEditorPlaySettings>();
	UTrueP2PEditorSettings* Settings = GetMutableDefault<UTrueP2PEditorSettings>();
	const bool bPlugin = Entry.EngineNetMode < 0;
	PlaySettings->SetPlayNetMode(bPlugin ? PIE_Standalone : static_cast<EPlayNetMode>(Entry.EngineNetMode));
	PlaySettings->PostEditChange();
	PlaySettings->SaveConfig();
	Settings->PlayNetMode = bPlugin ? Entry.PluginMode : ETrueP2PNetMode::Off;
	Settings->SaveConfig();
}

bool FTrueP2PPlayMenu::IsSelected(const FTrueP2PPlayMenuEntry& Entry)
{
	const ETrueP2PNetMode PluginMode = GetDefault<UTrueP2PEditorSettings>()->PlayNetMode;
	if (PluginMode != ETrueP2PNetMode::Off)
	{
		return Entry.EngineNetMode < 0 && Entry.PluginMode == PluginMode;
	}
	EPlayNetMode EngineMode = PIE_Standalone;
	GetDefault<ULevelEditorPlaySettings>()->GetPlayNetMode(EngineMode);
	return Entry.EngineNetMode == static_cast<int32>(EngineMode);
}

#undef LOCTEXT_NAMESPACE
