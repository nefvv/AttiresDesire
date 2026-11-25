using UnrealBuildTool;

// CommonUI base widgets, view models, screen flow. Top of the runtime dependency graph.
public class ADUI : ModuleRules
{
	public ADUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UMG", "ADCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "ADGame", "ADCharacter", "ADBackend" });
	}
}
