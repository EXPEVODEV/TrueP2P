// TrueP2PCoreのモジュール。通信、UObjectの派生、時計、乱数に触らない。
// CoreUObjectは、Blueprintにも出す値の型にUSTRUCTとUENUMを付けるためだけに使う。
using UnrealBuildTool;

public class TrueP2PCore : ModuleRules
{
	public TrueP2PCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 警告を0に保つ。警告はすべてエラーにする。
		bWarningsAsErrors = true;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });
	}
}
