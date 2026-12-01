#include "ToonLook.h"

#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace ToonMaterials
{
	UMaterialInstanceDynamic* MakeToonInstance(const UToonLookSettings& Settings, UMaterialInterface* Source, UObject* Outer)
	{
		const bool bMasked = Source && Source->GetBlendMode() == BLEND_Masked;
		UMaterialInterface* Parent = bMasked && Settings.ToonMaterialMasked ? Settings.ToonMaterialMasked.Get() : Settings.ToonMaterial.Get();
		if (!Parent)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Parent, Outer);
		if (Source)
		{
			FLinearColor Color;
			if (Source->GetVectorParameterValue(FHashedMaterialParameterInfo(ColorParameter), Color))
			{
				Instance->SetVectorParameterValue(ColorParameter, Color);
			}
			UTexture* Texture = nullptr;
			if (Source->GetTextureParameterValue(FHashedMaterialParameterInfo(TextureParameter), Texture) && Texture)
			{
				Instance->SetTextureParameterValue(TextureParameter, Texture);
			}
		}
		return Instance;
	}
}
