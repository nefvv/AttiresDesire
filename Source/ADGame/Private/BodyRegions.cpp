#include "BodyRegions.h"

namespace BodyRegions
{
	FName Resolve(const UDataTable& Table, FName Body, const FVector& RestPoint, TFunctionRef<bool(EItemSlot)> HasItemInSlot)
	{
		FName Best = NAME_None;
		int32 BestPriority = MIN_int32;
		for (const TPair<FName, uint8*>& Pair : Table.GetRowMap())
		{
			const FBodyRegionRow* Row = reinterpret_cast<const FBodyRegionRow*>(Pair.Value);
			if (!Row || !Row->PickBodies.Contains(Body))
			{
				continue;
			}
			if (Best != NAME_None && Row->PickPriority <= BestPriority)
			{
				continue;
			}
			if (Row->PickZones.Num() > 0 && !Row->PickZones.ContainsByPredicate([&RestPoint](const FBodyRegionZone& Zone) { return Zone.Contains(RestPoint); }))
			{
				continue;
			}
			if (Row->bRequiresItem && !Row->ItemSlots.ContainsByPredicate([&HasItemInSlot](EItemSlot Slot) { return HasItemInSlot(Slot); }))
			{
				continue;
			}
			Best = Pair.Key;
			BestPriority = Row->PickPriority;
		}
		return Best;
	}

	FName FindRegionForSlot(const UDataTable& Table, EItemSlot Slot)
	{
		for (const FName RowName : Table.GetRowNames())
		{
			const FBodyRegionRow* Row = Table.FindRow<FBodyRegionRow>(RowName, TEXT("FindRegionForSlot"), false);
			if (Row && Row->ItemSlots.Contains(Slot))
			{
				return RowName;
			}
		}
		return NAME_None;
	}

	TArray<FName> GetRegionIds(const UDataTable& Table)
	{
		return Table.GetRowNames();
	}
}
