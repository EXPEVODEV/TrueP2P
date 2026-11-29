// EOSのコネクターのモジュール。別のプラグインで、デフォルトで無効。
using UnrealBuildTool;

public class TrueP2PEOS : ModuleRules
{
	public TrueP2PEOS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 警告を0に保つ。警告はすべてエラーにする。
		bWarningsAsErrors = true;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "TrueP2P", "OnlineSubsystemUtils", "SocketSubsystemEOS" });
		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore" });
	}
}
