#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CharacterObjectBuilder.generated.h"

class UCustomizableObject;
class UItemDefinition;
class USkeletalMesh;

/** Input of UCharacterObjectBuilder::Build (filled by Scripts/Editor/build_character_object.py). */
USTRUCT(BlueprintType)
struct ADEDITOR_API FCharacterObjectSpec
{
	GENERATED_BODY()

	/** Base body (all LODs are used). */
	UPROPERTY(BlueprintReadWrite, Category = "Character Object")
	TObjectPtr<USkeletalMesh> BodyMesh;

	/** Body material slots whose sections hide regions under items (skin). Never the underwear (FR-125). */
	UPROPERTY(BlueprintReadWrite, Category = "Character Object")
	TArray<FName> HideableBodySlots;

	/** Body region name (UItemDefinition::HidesBodyRegions) -> mesh with the region's body faces at exact body positions. */
	UPROPERTY(BlueprintReadWrite, Category = "Character Object")
	TMap<FName, TObjectPtr<USkeletalMesh>> HideRegions;

	/** Items to offer (retired ones are skipped). */
	UPROPERTY(BlueprintReadWrite, Category = "Character Object")
	TArray<TObjectPtr<UItemDefinition>> Items;

	/** Default item per slot. A slot with a default can't be empty; slots without one default to empty. */
	UPROPERTY(BlueprintReadWrite, Category = "Character Object")
	TArray<FName> DefaultItems;
};

/**
 * Generates the Mutable graph of CO_Character from the item definitions (spec §5.4, NFR-061: a new
 * item needs a rebuild, no code or hand-made graph change). Editor only. The graph is reviewable
 * through this code instead of a hand-edited binary asset (CLAUDE.md §6).
 *
 * Graph: base object "Character" with one skeletal mesh component (CharacterObjectNames::BodyComponent)
 * made from all body LODs/sections; real-time morph targets on (body slider morphs, D17 approach 2).
 * Per slot one object group (parameter name ItemSlots::ParameterName, e.g. "hair") with one child
 * object per item (option name = ItemId); each child merges its item mesh into the body component
 * and removes its HidesBodyRegions from the hideable body sections (Remove Mesh, matched by position).
 *
 * Mutable's node classes are private to its editor module, so nodes are created through the public
 * UEdGraph / UCustomizableObjectNode API and configured by property reflection. If Mutable renames a
 * node class or property, Build fails with a message naming it (no silent partial graph).
 */
UCLASS()
class ADEDITOR_API UCharacterObjectBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Replaces the whole graph of Object with one built from Spec. OutReport lists what was built or the problems. */
	UFUNCTION(BlueprintCallable, Category = "AttiresDesire|Editor")
	static bool Build(UCustomizableObject* Object, const FCharacterObjectSpec& Spec, FString& OutReport);

	/** Compiles Object synchronously (optimization Maximum, as cooked). False on errors. */
	UFUNCTION(BlueprintCallable, Category = "AttiresDesire|Editor")
	static bool Compile(UCustomizableObject* Object, FString& OutReport);

	/** Tag on hideable body sections; Remove Mesh modifiers of items target it. */
	static const TCHAR* HideableTag;
};
