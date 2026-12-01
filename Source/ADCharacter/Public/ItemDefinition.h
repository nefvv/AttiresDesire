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

	/** Mutable's option name of an empty "one or none" group. */
	inline const TCHAR* EmptyOption = TEXT("None");
}
