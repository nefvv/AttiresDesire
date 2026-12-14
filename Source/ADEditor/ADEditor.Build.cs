using UnrealBuildTool;

// Editor-only: validators, catalog + credits export, import helpers. Never referenced by runtime modules.
public class ADEditor : ModuleRules
{
	public ADEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "DataValidation", "SkeletalMeshUtilitiesCommon", "TargetPlatform", "PhysicsUtilities", "CustomizableObject", "CustomizableObjectEditor", "AssetRegistry", "ADCore", "ADCharacter", "Json" });
	}
}
