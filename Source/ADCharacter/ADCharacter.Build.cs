using UnrealBuildTool;

// Mutable assembler, item catalog, materials, decals, thumbnails. Never depends on ADBackend, ADGame or ADUI.
public class ADCharacter : ModuleRules
{
	public ADCharacter(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "ADCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "CustomizableObject", "RenderCore" });
	}
}
