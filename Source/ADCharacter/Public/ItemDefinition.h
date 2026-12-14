#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ItemDefinition.generated.h"

class USkeletalMesh;
class UTexture2D;

/** Catalog slot of an item (spec §5.4). Also the CharacterData key and the Mutable parameter (ItemSlots::ParameterName). */
UENUM(BlueprintType)
enum class EItemSlot : uint8
{
	Top,
	Bottom,
	FullBody,
	Outerwear,
	Legwear,
	Shoes,
	Hair,
	Accessory,
	Eyes,
	Brows,
	Mouth,
	Lipstick,
	Blush,
	Eyeshadow,
	Eyeliner,
	FaceDetail,
	Pose
};

/** Accessory sub-slot: max 1 item each (spec §4.1). */
UENUM(BlueprintType)
enum class EAccessorySlot : uint8
{
	None,
	Head,
	Face,
	Ears,
	Neck,
	Wrist,
	Hand,
	Waist,
	Back
};

/** Where an asset comes from (spec §10.1, §10.3). */
UENUM(BlueprintType)
enum class EAssetSource : uint8
{
	Own,
	MakeHuman,
	OpenSource,
	AIGenerated,
	Commissioned,
	Bought
};

/** License record of an asset (spec §10.3, FR-133-FR-135). Checked by ADEditor's license validator. */
USTRUCT(BlueprintType)
struct ADCHARACTER_API FAssetLicense
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	EAssetSource Source = EAssetSource::Own;

	/** Who made / cleaned up the asset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	FString Author;

	/** SPDX id, e.g. CC0-1.0, CC-BY-4.0 (open-source / MakeHuman). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	FString Spdx;

	/** Shown in Credits (required for CC-BY). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	FString Attribution;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	FString OriginUrl;

	/** AI-generated: tool + version (e.g. Meshy 6). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	FString Generator;

	/** File in ArtSource/licenses/. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	FString TermsRef;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	FDateTime CreatedAt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "License")
	bool bApprovedShareAlike = false;
};

/** A colorable region of an item (1-3 per item, spec §6.1 tinting). */
USTRUCT(BlueprintType)
struct ADCHARACTER_API FColorRegion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FName Name;

	/** sRGB default color. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FColor DefaultColor = FColor::White;
};

/**
 * Measured size of an item's mesh (LOD0 unless noted), recorded by the import script and checked against
 * the per-item budgets (spec §7.4, ItemBudgets) by the validators. Lets perf tooling and the catalog
 * export know an item's cost without loading its mesh.
 */
USTRUCT(BlueprintType)
struct ADCHARACTER_API FItemStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Budget")
	int32 Triangles = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Budget")
	int32 Sections = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Budget")
	int32 Bones = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Budget")
	int32 LodCount = 0;

	/** Texture memory of the textures used by the mesh's materials, all mips, in KB (informational, not part of the stale check). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Budget")
	int32 TextureKB = 0;
};

/**
 * One catalog item (spec §5.4, NFR-061): a new item is its assets plus one of these, no code change.
 * DA_<ItemId> under Content/AttiresDesire/Items/<Slot>/<ItemId>/.
 *
 * M0: Mesh is the item's skeletal mesh (skinned to the body skeleton, carrying the body slider morphs,
 * spec §5.2 approach 2). CO_Character is generated from all item definitions (ADEditor
 * UCharacterObjectBuilder): slot -> Mutable group, ItemId -> option. The fallback assembler
 * (leader pose) uses Mesh directly.
 */
UCLASS(BlueprintType)
class ADCHARACTER_API UItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Asset Manager primary asset type of items. */
	static const FPrimaryAssetType PrimaryAssetType;

	/** Stable id, e.g. top_hoodie_01. Never reused, also not after retiring (NFR-031). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FName ItemId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	EItemSlot Slot = EItemSlot::Top;

	/** Accessories only. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item", meta = (EditCondition = "Slot == EItemSlot::Accessory"))
	EAccessorySlot AccessorySlot = EAccessorySlot::None;

	/** Base bodies the item fits (FR-031), e.g. body_a. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TArray<FName> CompatibleBases;

	/** Skeletal mesh of the item, skinned to the base skeleton with the body slider morph targets. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TSoftObjectPtr<UTexture2D> Thumbnail;

	/** 1-3 colorable regions (FR-026). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TArray<FColorRegion> ColorRegions;

	/** Body regions removed under this item (spec §5.2 body hiding), e.g. torso. Never the underwear (FR-125). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TArray<FName> HidesBodyRegions;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	TArray<FName> Tags;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FAssetLicense License;

	/** Measured by the import script (UItemImportLibrary::RefreshStats); see FItemStats. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FItemStats Stats;

	/**
	 * This item is the fallback of its slot (spec §4.1a, §5.4): used for unknown ids and retired items without
	 * a replacement. At most one per slot; required slots (ItemSlots::RequiresItem) that have items need one.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	bool bSlotFallback = false;

	/** Retired items stay in the catalog forever (NFR-031): characters that use them load with ReplacedBy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	bool bRetired = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item", meta = (EditCondition = "bRetired"))
	FName ReplacedBy;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
};

namespace ItemSlots
{
	/** Name of a slot as used in CharacterData and as Mutable parameter (group) name: lower camel case, e.g. "hair", "fullBody". */
	ADCHARACTER_API FString ParameterName(EItemSlot Slot);

	/** Inverse of ParameterName (case-insensitive). Returns false for unknown names. */
	ADCHARACTER_API bool FromParameterName(const FString& Name, EItemSlot& OutSlot);

	/** Lower camel case name of an accessory slot ("head", "wrist", ...). Empty for None. */
	ADCHARACTER_API FString AccessorySlotName(EAccessorySlot Slot);

	/** Folder / enum name of a slot, e.g. "FullBody": Content/AttiresDesire/Items/<SlotFolder>/<ItemId>/. */
	ADCHARACTER_API FString FolderName(EItemSlot Slot);

	/** True for slots CharacterData always fills (hair.style, face eyes/brows/mouth, pose): they need a fallback item (spec §4.1a). */
	ADCHARACTER_API bool RequiresItem(EItemSlot Slot);

	/** Required id prefix of a slot ("top_", "hair_", ...), empty when ids of the slot are named freely (eyes_02, lip_01, glasses_round_01). */
	ADCHARACTER_API FString IdPrefix(EItemSlot Slot);

	/** Mutable's option name of an empty "one or none" group. */
	inline const TCHAR* EmptyOption = TEXT("None");
}
