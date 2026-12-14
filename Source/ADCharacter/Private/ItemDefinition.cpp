#include "ItemDefinition.h"

const FPrimaryAssetType UItemDefinition::PrimaryAssetType(TEXT("Item"));

FPrimaryAssetId UItemDefinition::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(PrimaryAssetType, ItemId);
}

namespace ItemSlots
{
	FString ParameterName(EItemSlot Slot)
	{
		const UEnum* Enum = StaticEnum<EItemSlot>();
		FString Name = Enum->GetNameStringByValue(static_cast<int64>(Slot));
		if (!Name.IsEmpty())
		{
			Name[0] = FChar::ToLower(Name[0]);
		}
		return Name;
	}

	bool FromParameterName(const FString& Name, EItemSlot& OutSlot)
	{
		const UEnum* Enum = StaticEnum<EItemSlot>();
		for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index) // last entry is _MAX
		{
			if (Enum->GetNameStringByIndex(Index).Equals(Name, ESearchCase::IgnoreCase))
			{
				OutSlot = static_cast<EItemSlot>(Enum->GetValueByIndex(Index));
				return true;
			}
		}
		return false;
	}

	FString AccessorySlotName(EAccessorySlot Slot)
	{
		if (Slot == EAccessorySlot::None)
		{
			return FString();
		}
		FString Name = StaticEnum<EAccessorySlot>()->GetNameStringByValue(static_cast<int64>(Slot));
		Name[0] = FChar::ToLower(Name[0]);
		return Name;
	}

	FString FolderName(EItemSlot Slot)
	{
		return StaticEnum<EItemSlot>()->GetNameStringByValue(static_cast<int64>(Slot));
	}

	bool RequiresItem(EItemSlot Slot)
	{
		switch (Slot)
		{
		case EItemSlot::Hair:
		case EItemSlot::Eyes:
		case EItemSlot::Brows:
		case EItemSlot::Mouth:
		case EItemSlot::Pose:
			return true;
		default:
			return false;
		}
	}

	FString IdPrefix(EItemSlot Slot)
	{
		switch (Slot)
		{
		case EItemSlot::Top: return TEXT("top_");
		case EItemSlot::Bottom: return TEXT("bottom_");
		case EItemSlot::FullBody: return TEXT("fullbody_");
		case EItemSlot::Outerwear: return TEXT("outerwear_");
		case EItemSlot::Legwear: return TEXT("legwear_");
		case EItemSlot::Shoes: return TEXT("shoes_");
		case EItemSlot::Hair: return TEXT("hair_");
		default: return FString();
		}
	}
}
