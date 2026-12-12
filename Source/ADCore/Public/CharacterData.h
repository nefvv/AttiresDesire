#pragma once

#include "CoreMinimal.h"
#include "CharacterData.generated.h"

/**
 * CharacterData (spec §4, Schema/character.schema.json). Single source of truth for a character:
 * the creator edits it, the assembler renders it, the server stores it as JSON. No meshes.
 *
 * All ids (items, shapes, slider names, poses) are plain strings; ADCore only checks their format.
 * Whether they exist in the item catalog is checked against catalog data later (spec §4.1).
 * Colors are "#RRGGBB" in sRGB, uppercase hex.
 * "null" slots in the JSON (spec §4) are represented by an empty Id / Style: see IsSet().
 */

/** Schema version written by this build. Older versions are migrated on load (NFR-030). */
namespace ADCharacterData
{
	constexpr int32 CurrentSchemaVersion = 1;
	/** Max size of the canonical (condensed) serialized JSON in bytes (spec §4.1). */
	constexpr int32 MaxSerializedBytes = 8192;
	/** Max size of raw input accepted before parsing. Larger than MaxSerializedBytes so pretty-printed exports still load. */
	constexpr int32 MaxInputBytes = 32768;
	constexpr int32 MaxBodySliders = 32;
	constexpr int32 MaxFaceSliders = 32;
	constexpr int32 MaxFaceDetails = 8;
	constexpr int32 MaxAccessories = 8;
	constexpr int32 MaxColorsPerItem = 8;
	constexpr int32 MaxIdLength = 64;
	constexpr int32 MaxSliderNameLength = 32;
	constexpr int32 MaxCatalogVersionLength = 32;
}

/** An outfit slot or accessory: item id plus one color per color region. Empty Id = slot is empty (JSON null). */
USTRUCT(BlueprintType)
struct ADCORE_API FCharacterItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	TArray<FString> Colors;

	bool IsSet() const { return !Id.IsEmpty(); }
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterSkin
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Tone = TEXT("#F2C9A9");
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterEyes
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Shape;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString IrisLeft = TEXT("#3A7BD5");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString IrisRight = TEXT("#3A7BD5");
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterBrows
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Style;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Color = TEXT("#3B2A20");
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterMouth
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Style;
};

/** Face detail decal (freckles, moles, ...), with opacity. */
USTRUCT(BlueprintType)
struct ADCORE_API FCharacterFaceDetail
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	float Opacity = 1.f;
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterFace
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterEyes Eyes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterBrows Brows;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterMouth Mouth;

	/** Face slider name -> 0..1 (0.5 = neutral). Names are validated against data, not here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	TMap<FString, float> Sliders;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	TArray<FCharacterFaceDetail> Details;
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterHair
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Style;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Color = TEXT("#2B1B17");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Highlight = TEXT("#7A4A3A");
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterOutfit
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterItem Top;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterItem Bottom;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterItem FullBody;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterItem Outerwear;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterItem Legwear;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterItem Shoes;
};

/** A make-up layer. Empty Style = layer is off (JSON null). */
USTRUCT(BlueprintType)
struct ADCORE_API FCharacterMakeupLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Style;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Color = TEXT("#FFFFFF");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	float Opacity = 1.f;

	bool IsSet() const { return !Style.IsEmpty(); }
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterMakeup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterMakeupLayer Lipstick;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterMakeupLayer Blush;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterMakeupLayer Eyeshadow;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterMakeupLayer Eyeliner;
};

USTRUCT(BlueprintType)
struct ADCORE_API FCharacterData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	int32 SchemaVersion = ADCharacterData::CurrentSchemaVersion;

	/** Item catalog version the character was made with (informational; free-form token). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString CatalogVersion;

	/** Base body id (FR-020). Only body_a until M5; this default is the one allowed hard-coding (CLAUDE.md §7). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Base = TEXT("body_a");

	/** Body slider name -> 0..1 (0.5 = neutral). Missing sliders mean neutral. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	TMap<FString, float> Body;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterSkin Skin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterFace Face;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterHair Hair;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterOutfit Outfit;

	/** At most one per accessory slot (slot comes from the catalog). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	TArray<FCharacterItem> Accessories;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FCharacterMakeup Makeup;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterData")
	FString Pose;
};
