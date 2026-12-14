#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ItemImportLibrary.generated.h"

/** C++ helpers for Scripts/Editor/import_item.py: the Python script only moves data, the rules live here (one implementation with the validators). */
UCLASS()
class ADEDITOR_API UItemImportLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Problems of a license record (empty = complete): the same rules as the license validator (FR-133, CLAUDE.md §11). Also checks that TermsRef exists. */
	UFUNCTION(BlueprintCallable, Category = "AD|Items")
	static TArray<FString> CheckLicense(const FAssetLicense& License);

	/** Measures the item's mesh (LOD0 triangles, sections, bones, LODs, textures) into Item.Stats. False when the item has no loadable mesh. */
	UFUNCTION(BlueprintCallable, Category = "AD|Items")
	static bool RefreshStats(UItemDefinition* Item);

	/** All rules of the item validator for this item (errors and warnings as text; warnings start with "warning: "). */
	UFUNCTION(BlueprintCallable, Category = "AD|Items")
	static TArray<FString> CheckItem(UItemDefinition* Item);

	/** The `ColorGroup` material parameter value for the materials of items of Slot (CharacterColors::GroupForSlot), so Python never mirrors the numbers. */
	UFUNCTION(BlueprintCallable, Category = "AD|Items")
	static int32 ColorGroupForItem(EItemSlot Slot, EAccessorySlot AccessorySlot);

	/** The `ColorGroup` value of a base body part: "skin", "eyes" or "brows"; -1 for other names. */
	UFUNCTION(BlueprintCallable, Category = "AD|Items")
	static int32 ColorGroupForBodyPart(const FString& Part);

	/** Appends the id to Schema/item-ids.json (idempotent). */
	UFUNCTION(BlueprintCallable, Category = "AD|Items")
	static bool AddToLedger(FName ItemId);
};
