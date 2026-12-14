#pragma once

#include "CoreMinimal.h"
#include "CreatorOrbit.h"
#include "Engine/DataTable.h"
#include "ItemDefinition.h"
#include "BodyRegions.generated.h"

/** Trace channel of the creator's region picking (Config/DefaultEngine.ini, "CreatorPick"; spec §8.2a). Only the character's body blocks it. */
#define CREATOR_PICK_CHANNEL ECC_GameTraceChannel1

/** A capsule of a region's highlight: bone A to bone B (plus offsets), radius in cm at the reference body height. */
USTRUCT(BlueprintType)
struct ADGAME_API FBodyRegionSegment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FName BoneA;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FName BoneB;

	/** Added to the bone positions, in the body's reference-pose axes (cm at the reference body height; +Y front, +Z up). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FVector OffsetA = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FVector OffsetB = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region", meta = (ClampMin = "0.1"))
	float Radius = 6.f;
};

/** A box in the body's reference-pose component space (cm; +X left, +Y front, +Z up), to split a body between regions (face / hair). */
USTRUCT(BlueprintType)
struct ADGAME_API FBodyRegionZone
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FVector Min = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FVector Max = FVector::ZeroVector;

	bool Contains(const FVector& P) const { return P.X >= Min.X && P.X <= Max.X && P.Y >= Min.Y && P.Y <= Max.Y && P.Z >= Min.Z && P.Z <= Max.Z; }
};

/**
 * One clickable body region in DT_BodyRegions (spec §8.2a, FR-010, FR-011). The row name is the region id
 * ("face", "hair", "torso", "arms", "legs", "feet"); the table order is the order of gamepad cycling.
 */
USTRUCT(BlueprintType)
struct ADGAME_API FBodyRegionRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FText DisplayName;

	/** Creator category the region opens (spec §8.2: body, skin, face, eyes, hair, outfit, accessories, makeup, pose). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FName Category;

	/** Optional sub-section of the category. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FName SubSection;

	/** Physics-asset bodies (named like their bone) that belong to the region. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Picking")
	TArray<FName> PickBodies;

	/** If not empty, a hit on a pick body only counts when the hit point (reference-pose space) lies in one of the zones. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Picking")
	TArray<FBodyRegionZone> PickZones;

	/** Where several regions claim a body, the highest priority that matches (zone, required item) wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Picking")
	int32 PickPriority = 0;

	/** Item slots that belong to the region (hair -> hair, top -> torso ...): GetRegionForSlot, and with bRequiresItem the pickable condition. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Picking")
	TArray<EItemSlot> ItemSlots;

	/** The region can only be picked while an item is worn in one of ItemSlots (hair: bald characters have no hair to click). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Picking")
	bool bRequiresItem = false;

	/** Camera framing relative to the body height (as the presets), so it follows the height slider. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FCreatorCameraPresetSpec Framing;

	/** Turn to Yaw (relative to the subject's front) when focusing; otherwise the current yaw stays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	bool bSetYaw = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float Yaw = 0.f;

	/** Capsules (at most BodyRegions::MaxSegments) the hover highlight tints. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Highlight")
	TArray<FBodyRegionSegment> Highlight;

	/** Only materials of this color group are tinted (CharacterColors::Hair for the hair region); -1 = all. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Highlight")
	int32 HighlightColorGroup = -1;
};

namespace BodyRegions
{
	/** The highlight shader has this many capsule slots (MPC_Toon HighlightA0..5 / HighlightB0..5). */
	constexpr int32 MaxSegments = 6;

	/** Body height the radii and offsets of FBodyRegionSegment refer to (SK_BodyA at slider height 0.5, cm). */
	constexpr float ReferenceHeight = 159.1f;

	/**
	 * The region a hit on physics body Body at RestPoint (reference-pose component space) belongs to: among the rows that
	 * list Body, the highest PickPriority whose zones contain the point (no zones = anywhere) and whose required item is
	 * worn (HasItemInSlot). NAME_None if none.
	 */
	ADGAME_API FName Resolve(const UDataTable& Table, FName Body, const FVector& RestPoint, TFunctionRef<bool(EItemSlot)> HasItemInSlot);

	/** Region that owns Slot (first row listing it), NAME_None if none. */
	ADGAME_API FName FindRegionForSlot(const UDataTable& Table, EItemSlot Slot);

	/** Row names in table order (the cycling order). */
	ADGAME_API TArray<FName> GetRegionIds(const UDataTable& Table);
}
