using UnrealBuildTool;

// CommonUI base widgets, view models, screen flow. Top of the runtime dependency graph.
public class ADUI : ModuleRules
{
	public ADUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "UMG", "CommonUI", "CommonInput", "GameplayTags", "ADCore", "ADCharacter", "ADGame" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "RenderCore", "RHI", "ImageCore", "ADBackend" });
	}
}
