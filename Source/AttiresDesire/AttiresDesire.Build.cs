using UnrealBuildTool;

// Thin primary game module.
public class AttiresDesire : ModuleRules
{
	public AttiresDesire(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ADCore" });
	}
}
