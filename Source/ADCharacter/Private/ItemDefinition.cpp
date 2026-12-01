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
}
