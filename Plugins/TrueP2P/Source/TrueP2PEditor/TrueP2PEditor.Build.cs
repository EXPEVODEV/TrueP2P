// エディタ拡張のモジュール。Play メニュー、PIE での自動接続、詳細パネル。
using UnrealBuildTool;

public class TrueP2PEditor : ModuleRules
{
	public TrueP2PEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 警告を0に保つ。警告はすべてエラーにする。
		bWarningsAsErrors = true;
		// PIE の World と Actor を扱うので Engine を、モードの列挙型を使うので TrueP2PCore を直接持つ。
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "TrueP2PCore", "TrueP2P", "DeveloperSettings" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "ToolMenus", "Slate", "SlateCore", "PropertyEditor" });
	}
}
