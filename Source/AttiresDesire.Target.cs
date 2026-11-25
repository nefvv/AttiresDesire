using UnrealBuildTool;

public class AttiresDesireTarget : TargetRules
{
	public AttiresDesireTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "AttiresDesire", "ADCore", "ADCharacter", "ADBackend", "ADGame", "ADUI" });
	}
}
