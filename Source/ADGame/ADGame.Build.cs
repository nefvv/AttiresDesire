using UnrealBuildTool;

// Game mode, controller, creator stage, camera, input.
public class ADGame : ModuleRules
{
	public ADGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ADCore", "ADCharacter" });
		PrivateDependencyModuleNames.AddRange(new string[] {  });
	}
}
