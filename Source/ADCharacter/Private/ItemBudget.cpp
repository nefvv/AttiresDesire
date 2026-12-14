#include "ItemBudget.h"

namespace ItemBudgets
{
	FItemBudget ForSlot(EItemSlot Slot)
	{
		// Triangles: spec §7.4. Sections: character budget 12 (body 3) shared by hair, 6 outfit slots and accessories.
		// Bones: all item meshes use the 53 bone body skeleton, the limit is the character budget. Texture KB: 400 MB (High) shared by everything.
		constexpr int32 Bones = 160;
		switch (Slot)
		{
		case EItemSlot::Hair:      return { true, 20000, 2, Bones, 32 * 1024 };
		case EItemSlot::Top:
		case EItemSlot::Outerwear:
		case EItemSlot::FullBody:  return { true, 15000, 2, Bones, 32 * 1024 };
		case EItemSlot::Bottom:    return { true, 10000, 2, Bones, 32 * 1024 };
		case EItemSlot::Shoes:     return { true, 6000, 2, Bones, 16 * 1024 };
		case EItemSlot::Legwear:   return { true, 4000, 1, Bones, 8 * 1024 };
		case EItemSlot::Accessory: return { true, 4000, 1, Bones, 8 * 1024 };
		default:                   return {};
		}
	}
}
