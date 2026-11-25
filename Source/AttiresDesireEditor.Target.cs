using UnrealBuildTool;

public class AttiresDesireEditorTarget : TargetRules
{
	public AttiresDesireEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "AttiresDesire", "ADCore", "ADCharacter", "ADBackend", "ADGame", "ADUI", "ADEditor" });
	}
}
