#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ToonLook.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;

/**
 * How character surfaces are shaded (spec §6.1, D16 candidates). Compared in M0, chosen in D16.
 */
UENUM(BlueprintType)
enum class ECharacterShading : uint8
{
	/** Default-lit placeholder materials (reference, no toon look). */
	Lit,
	/** A: toon material functions. Unlit material computes a ramp from the light direction in MPC_Toon, plus rim light. */
	ToonMaterial,
	/** B: default-lit materials; a post-process material quantizes lighting on custom-stencil-marked pixels. */
	ToonPostProcess
};

/** Character outline method (spec §6.1). */
UENUM(BlueprintType)
enum class ECharacterOutline : uint8
{
	None,
	/** Mesh drawn again as overlay material: back faces only, pushed out along the normals (width in screen pixels). */
	InvertedHull,
	/** Post-process edge detection on custom depth / world normals of the marked pixels. */
	PostProcess
};

/**
 * Assets of the toon look variants (DA_ToonLook, built by Scripts/Editor/create_toon_materials.py).
 * Small; loaded with the stage level through the creator character.
 */
UCLASS(BlueprintType)
class ADCHARACTER_API UToonLookSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	/** A: master toon material (parameters Color, BaseColorTexture as the source materials). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Toon")
	TObjectPtr<UMaterialInterface> ToonMaterial;

	/** Masked variant of ToonMaterial for masked source materials (cut-out textures). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Toon")
	TObjectPtr<UMaterialInterface> ToonMaterialMasked;

	/** Inverted-hull outline, used as the mesh components' overlay material. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Toon")
	TObjectPtr<UMaterialInterface> HullOutlineMaterial;

	/** B: post-process cel shading of custom-stencil pixels. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Toon")
	TObjectPtr<UMaterialInterface> CelPostProcessMaterial;

	/** Post-process outline on custom depth. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Toon")
	TObjectPtr<UMaterialInterface> OutlinePostProcessMaterial;

	/** Light direction, colors and ramp parameters shared by all toon materials. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Toon")
	TObjectPtr<UMaterialParameterCollection> ToonParameters;

	/** Custom stencil value that marks character pixels for the post-process variants. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Toon", meta = (ClampMin = "1", ClampMax = "255"))
	int32 CharacterStencil = 1;
};

namespace ToonMaterials
{
	/** Parameter names shared by placeholder (M_Placeholder*) and toon materials. */
	inline const TCHAR* ColorParameter = TEXT("Color");
	inline const TCHAR* TextureParameter = TEXT("BaseColorTexture");

	/** MPC_Toon parameter names. */
	inline const TCHAR* LightDirection = TEXT("LightDirection");
	inline const TCHAR* LightColor = TEXT("LightColor");
	inline const TCHAR* OutlineWidth = TEXT("OutlineWidth");
	/** Region hover highlight (spec §8.2a): capsules HighlightA0..5 (xyz world position, w radius cm) to HighlightB0..5 (xyz); HighlightColor rgb + a = strength (0 = off); HighlightGroup = ColorGroup tinted (-1 = all). */
	inline const TCHAR* HighlightColor = TEXT("HighlightColor");
	inline const TCHAR* HighlightGroup = TEXT("HighlightGroup");
	constexpr int32 HighlightSegments = 6;

	/**
	 * Toon (variant A) instance for Source: a dynamic instance of Settings' toon material (masked one for
	 * masked sources) with Source's Color and BaseColorTexture. Null if Settings has no toon material.
	 */
	ADCHARACTER_API UMaterialInstanceDynamic* MakeToonInstance(const UToonLookSettings& Settings, UMaterialInterface* Source, UObject* Outer);
}
