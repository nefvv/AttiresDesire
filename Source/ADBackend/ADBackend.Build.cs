using UnrealBuildTool;

// Supabase HTTP client (auth, REST, storage, functions). Never depends on ADCharacter, ADGame or ADUI.
public class ADBackend : ModuleRules
{
	public ADBackend(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "ADCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "HTTP", "Json", "JsonUtilities" });
	}
}
