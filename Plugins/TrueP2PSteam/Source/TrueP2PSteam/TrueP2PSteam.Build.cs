// Steamのコネクターのモジュール。別のプラグインで、デフォルトで無効。
// TrueP2PCoreはSteamを参照しない。Steamの参照はこのモジュールだけに置く。
using UnrealBuildTool;

public class TrueP2PSteam : ModuleRules
{
	public TrueP2PSteam(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 警告を0に保つ。警告はすべてエラーにする。
		bWarningsAsErrors = true;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "TrueP2P", "SteamSockets" });
		PrivateDependencyModuleNames.AddRange(new string[] { "NetCore", "PacketHandler", "Sockets", "OnlineSubsystem", "OnlineSubsystemSteam", "SteamShared" });
		AddEngineThirdPartyPrivateStaticDependencies(Target, "Steamworks");
	}
}
