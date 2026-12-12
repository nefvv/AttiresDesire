using UnrealBuildTool;

// Game mode, controller, creator stage, camera, input.
public class ADGame : ModuleRules
{
	public ADGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "DeveloperSettings", "ADCore", "ADCharacter" });
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI", "ImageCore" });

		// Developer slider panel (CreatorDevPanel.cpp): Slate is only linked outside Shipping, and the
		// panel's code is compiled out of Shipping with #if !UE_BUILD_SHIPPING.
		if (Target.Configuration != UnrealTargetConfiguration.Shipping)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		}
	}
}
