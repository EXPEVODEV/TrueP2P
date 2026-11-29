// UEと接続する層のモジュール。TrueP2PCoreの判断を実際の通信と操作に変える。EOSとSteamは参照しない。
using UnrealBuildTool;

public class TrueP2P : ModuleRules
{
	public TrueP2P(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 警告を0に保つ。警告はすべてエラーにする。
		bWarningsAsErrors = true;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "TrueP2PCore", "OnlineSubsystemUtils", "DeveloperSettings" });
		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore", "Sockets" });
	}
}
