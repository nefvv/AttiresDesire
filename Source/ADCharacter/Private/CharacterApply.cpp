#include "CharacterApply.h"

#include "ADCharacterLog.h"
#include "CharacterDataJson.h"
#include "Components/SkeletalMeshComponent.h"
#include "ItemCatalog.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace CharacterColors
{
	int32 GroupForSlot(EItemSlot Slot, EAccessorySlot AccessorySlot)
	{
		switch (Slot)
		{
		case EItemSlot::Hair: return Hair;
		case EItemSlot::Eyes: return Eyes;
		case EItemSlot::Brows: return Brows;
		case EItemSlot::Accessory: return AccessoryBase + static_cast<int32>(AccessorySlot);
		default: return ItemBase + static_cast<int32>(Slot);
		}
	}

	bool ParseSrgb(const FString& Hex, FLinearColor& Out)
	{
		if (!FCharacterDataJson::IsValidColor(Hex))
		{
			return false;
		}
		// FColor::FromHex accepts "#RRGGBB"; FromSRGBColor applies the exact sRGB transfer curve.
		Out = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
		Out.A = 1.f;
		return true;
	}

	bool FRegionColors::operator==(const FRegionColors& Other) const
	{
		if (Num != Other.Num)
		{
			return false;
		}
		for (int32 i = 0; i < Num; ++i)
		{
			if (!Colors[i].Equals(Other.Colors[i], 1e-6f))
			{
				return false;
			}
		}
		return true;
	}

	namespace
	{
		void AddRegion(FRegionColors& Group, const FString& Hex)
		{
			FLinearColor Color;
			if (Group.Num < MaxRegions && ParseSrgb(Hex, Color))
			{
				Group.Colors[Group.Num++] = Color;
			}
		}

		void AddGroup(FColorTable& Table, int32 Id, const TArray<FString>& Hexes)
		{
			FRegionColors Group;
			for (const FString& Hex : Hexes)
			{
				AddRegion(Group, Hex);
			}
			if (Group.Num > 0)
			{
				Table.Add(Id, Group);
			}
		}
	}

	FColorTable BuildTable(const FCharacterData& Data, const FItemCatalog* Catalog)
	{
		FColorTable Table;
		AddGroup(Table, Skin, { Data.Skin.Tone });
		AddGroup(Table, Eyes, { Data.Face.Eyes.IrisLeft, Data.Face.Eyes.IrisRight });
		AddGroup(Table, Brows, { Data.Face.Brows.Color });
		AddGroup(Table, Hair, { Data.Hair.Color, Data.Hair.Highlight });

		FCharacterData& Mutable = const_cast<FCharacterData&>(Data); // ItemColors hands out a pointer; nothing is written
		for (const EItemSlot Slot : { EItemSlot::Top, EItemSlot::Bottom, EItemSlot::FullBody, EItemSlot::Outerwear, EItemSlot::Legwear, EItemSlot::Shoes })
		{
			if (!CharacterApply::GetItemId(Data, Slot).IsEmpty())
			{
				AddGroup(Table, GroupForSlot(Slot), *CharacterApply::ItemColors(Mutable, Slot));
			}
		}
		if (Catalog)
		{
			for (const FCharacterItem& Accessory : Data.Accessories)
			{
				if (const FCatalogItem* Item = Catalog->Find(FName(*Accessory.Id)))
				{
					AddGroup(Table, GroupForSlot(EItemSlot::Accessory, Item->AccessorySlot), Accessory.Colors);
				}
			}
		}
		return Table;
	}

	int32 Apply(const TArray<USkeletalMeshComponent*>& Components, const FColorTable& Table)
	{
		int32 Written = 0;
		for (USkeletalMeshComponent* Component : Components)
		{
			if (!Component)
			{
				continue;
			}
			const int32 NumMaterials = Component->GetNumMaterials();
			for (int32 Index = 0; Index < NumMaterials; ++Index)
			{
				UMaterialInterface* Material = Component->GetMaterial(Index);
				float GroupValue = 0.f;
				if (!Material || !Material->GetScalarParameterValue(FHashedMaterialParameterInfo(GroupParameter), GroupValue))
				{
					continue;
				}
				const FRegionColors* Colors = Table.Find(FMath::RoundToInt(GroupValue));
				if (!Colors)
				{
					continue;
				}
				UMaterialInstanceDynamic* Instance = Cast<UMaterialInstanceDynamic>(Material);
				if (!Instance)
				{
					Instance = Component->CreateAndSetMaterialInstanceDynamicFromMaterial(Index, Material);
				}
				if (!Instance)
				{
					continue;
				}
				for (int32 Region = 0; Region < Colors->Num; ++Region)
				{
					Instance->SetVectorParameterValue(RegionColorParameters[Region], Colors->Colors[Region]);
				}
				++Written;
			}
		}
		return Written;
	}
}

namespace CharacterApply
{
	namespace
	{
		FCharacterItem* OutfitItem(FCharacterData& Data, EItemSlot Slot)
		{
			switch (Slot)
			{
			case EItemSlot::Top: return &Data.Outfit.Top;
			case EItemSlot::Bottom: return &Data.Outfit.Bottom;
			case EItemSlot::FullBody: return &Data.Outfit.FullBody;
			case EItemSlot::Outerwear: return &Data.Outfit.Outerwear;
			case EItemSlot::Legwear: return &Data.Outfit.Legwear;
			case EItemSlot::Shoes: return &Data.Outfit.Shoes;
			default: return nullptr;
			}
		}

		FString* IdRef(FCharacterData& Data, EItemSlot Slot)
		{
			switch (Slot)
			{
			case EItemSlot::Hair: return &Data.Hair.Style;
			case EItemSlot::Eyes: return &Data.Face.Eyes.Shape;
			case EItemSlot::Brows: return &Data.Face.Brows.Style;
			case EItemSlot::Mouth: return &Data.Face.Mouth.Style;
			case EItemSlot::Pose: return &Data.Pose;
			default:
				{
					FCharacterItem* Item = OutfitItem(Data, Slot);
					return Item ? &Item->Id : nullptr;
				}
			}
		}

		constexpr EItemSlot SingleSlots[] = {
			EItemSlot::Hair, EItemSlot::Eyes, EItemSlot::Brows, EItemSlot::Mouth, EItemSlot::Pose,
			EItemSlot::Top, EItemSlot::Bottom, EItemSlot::FullBody, EItemSlot::Outerwear, EItemSlot::Legwear, EItemSlot::Shoes };

		bool SameValue(float A, float B) { return FMath::IsNearlyEqual(A, B, 1e-4f); }
	}

	TArray<TPair<EItemSlot, FString>> ItemsOf(const FCharacterData& Data)
	{
		FCharacterData& Mutable = const_cast<FCharacterData&>(Data);
		TArray<TPair<EItemSlot, FString>> Result;
		for (const EItemSlot Slot : SingleSlots)
		{
			Result.Emplace(Slot, *IdRef(Mutable, Slot));
		}
		return Result;
	}

	bool SetItemId(FCharacterData& Data, EItemSlot Slot, const FString& Id)
	{
		FString* Ref = IdRef(Data, Slot);
		if (!Ref)
		{
			return false;
		}
		if (*Ref != Id)
		{
			*Ref = Id;
			if (FCharacterItem* Item = OutfitItem(Data, Slot))
			{
				Item->Colors.Reset(); // ApplyFallbacks fits the new item's region defaults
			}
		}
		return true;
	}

	FString GetItemId(const FCharacterData& Data, EItemSlot Slot)
	{
		const FString* Ref = IdRef(const_cast<FCharacterData&>(Data), Slot);
		return Ref ? *Ref : FString();
	}

	TArray<FString>* ItemColors(FCharacterData& Data, EItemSlot Slot)
	{
		FCharacterItem* Item = OutfitItem(Data, Slot);
		return Item ? &Item->Colors : nullptr;
	}

	TArray<FString> DefaultColors(const FCatalogItem& Item)
	{
		TArray<FString> Colors;
		for (const FColorRegion& Region : Item.ColorRegions)
		{
			Colors.Add(FString::Printf(TEXT("#%02X%02X%02X"), Region.DefaultColor.R, Region.DefaultColor.G, Region.DefaultColor.B));
		}
		return Colors;
	}

	FCharacterDiff Diff(const FCharacterData& From, const FCharacterData& To)
	{
		FCharacterDiff Result;

		TSet<FString> Keys;
		for (const TPair<FString, float>& Entry : From.Body) { Keys.Add(Entry.Key); }
		for (const TPair<FString, float>& Entry : To.Body) { Keys.Add(Entry.Key); }
		for (const FString& Key : Keys)
		{
			const float* A = From.Body.Find(Key);
			const float* B = To.Body.Find(Key);
			if (!SameValue(A ? *A : 0.5f, B ? *B : 0.5f))
			{
				Result.Sliders.Add(Key);
			}
		}
		Result.Sliders.Sort();

		for (const EItemSlot Slot : SingleSlots)
		{
			const FString NewId = GetItemId(To, Slot);
			if (GetItemId(From, Slot) != NewId)
			{
				Result.Items.Emplace(Slot, NewId);
			}
		}

		auto SameColors = [](const TArray<FString>& A, const TArray<FString>& B)
		{
			if (A.Num() != B.Num()) { return false; }
			for (int32 i = 0; i < A.Num(); ++i)
			{
				if (!A[i].Equals(B[i], ESearchCase::IgnoreCase)) { return false; }
			}
			return true;
		};
		auto SameColor = [](const FString& A, const FString& B) { return A.Equals(B, ESearchCase::IgnoreCase); };

		Result.bColors = !SameColor(From.Skin.Tone, To.Skin.Tone)
			|| !SameColor(From.Face.Eyes.IrisLeft, To.Face.Eyes.IrisLeft) || !SameColor(From.Face.Eyes.IrisRight, To.Face.Eyes.IrisRight)
			|| !SameColor(From.Face.Brows.Color, To.Face.Brows.Color)
			|| !SameColor(From.Hair.Color, To.Hair.Color) || !SameColor(From.Hair.Highlight, To.Hair.Highlight);
		FCharacterData& A = const_cast<FCharacterData&>(From);
		FCharacterData& B = const_cast<FCharacterData&>(To);
		for (const EItemSlot Slot : { EItemSlot::Top, EItemSlot::Bottom, EItemSlot::FullBody, EItemSlot::Outerwear, EItemSlot::Legwear, EItemSlot::Shoes })
		{
			Result.bColors |= !SameColors(*ItemColors(A, Slot), *ItemColors(B, Slot));
		}

		// Accessories (ids and colors), face details, make-up, face sliders, base, catalog version: not rendered yet.
		bool bAccessories = From.Accessories.Num() != To.Accessories.Num();
		for (int32 i = 0; !bAccessories && i < From.Accessories.Num(); ++i)
		{
			bAccessories = From.Accessories[i].Id != To.Accessories[i].Id || !SameColors(From.Accessories[i].Colors, To.Accessories[i].Colors);
		}
		bool bDetails = From.Face.Details.Num() != To.Face.Details.Num();
		for (int32 i = 0; !bDetails && i < From.Face.Details.Num(); ++i)
		{
			bDetails = From.Face.Details[i].Id != To.Face.Details[i].Id || !SameValue(From.Face.Details[i].Opacity, To.Face.Details[i].Opacity);
		}
		bool bFaceSliders = false;
		TSet<FString> FaceKeys;
		for (const TPair<FString, float>& Entry : From.Face.Sliders) { FaceKeys.Add(Entry.Key); }
		for (const TPair<FString, float>& Entry : To.Face.Sliders) { FaceKeys.Add(Entry.Key); }
		for (const FString& Key : FaceKeys)
		{
			const float* SA = From.Face.Sliders.Find(Key);
			const float* SB = To.Face.Sliders.Find(Key);
			bFaceSliders |= !SameValue(SA ? *SA : 0.5f, SB ? *SB : 0.5f);
		}
		auto SameLayer = [&](const FCharacterMakeupLayer& L, const FCharacterMakeupLayer& R)
		{
			if (!L.IsSet() && !R.IsSet())
			{
				return true; // an off layer is JSON null: its color and opacity don't exist
			}
			return L.Style == R.Style && SameColor(L.Color, R.Color) && SameValue(L.Opacity, R.Opacity);
		};
		const bool bMakeup = !SameLayer(From.Makeup.Lipstick, To.Makeup.Lipstick) || !SameLayer(From.Makeup.Blush, To.Makeup.Blush)
			|| !SameLayer(From.Makeup.Eyeshadow, To.Makeup.Eyeshadow) || !SameLayer(From.Makeup.Eyeliner, To.Makeup.Eyeliner);
		Result.bOther = bAccessories || bDetails || bFaceSliders || bMakeup || From.Base != To.Base || From.CatalogVersion != To.CatalogVersion
			|| From.SchemaVersion != To.SchemaVersion;
		return Result;
	}
}
