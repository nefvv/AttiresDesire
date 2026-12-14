#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"

/** Per-item budget of a slot (spec §7.4). Enforced by ADEditor's item validator (spec §10.4). */
struct FItemBudget
{
	/** Items of this slot carry a skeletal mesh. False: the slot is made of parameters / decals (eyes, make-up, face details, poses), a mesh is an error until the spec gives it a budget. */
	bool bHasMesh = false;
	int32 MaxTriangles = 0;
	int32 MaxSections = 0;
	/** Mesh bones; all of them must exist in the base skeleton, the limit only guards the 160 bone character budget (spec §7.3). */
	int32 MaxBones = 0;
	/** Textures used by the item's materials, all mips. */
	int32 MaxTextureKB = 0;
};

namespace ItemBudgets
{
	/** Spec §7.4: triangles per slot. Sections, bones and texture memory per item are the M1 allotments of the character budgets in spec §7.3. */
	ADCHARACTER_API FItemBudget ForSlot(EItemSlot Slot);

	/** Every item must have LOD0 and LOD1 (50 %, spec §7.3). */
	constexpr int32 RequiredLods = 2;
}
