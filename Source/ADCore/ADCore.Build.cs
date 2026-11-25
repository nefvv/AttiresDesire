using UnrealBuildTool;

// FCharacterData, JSON, validation, migrations, word filter. No UI, no rendering, no project dependencies.
public class ADCore : ModuleRules
{
	public ADCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "JsonUtilities" });
	}
}
