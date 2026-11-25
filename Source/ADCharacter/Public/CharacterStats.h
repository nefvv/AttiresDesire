#pragma once

#include "CoreMinimal.h"

class AActor;

/** Per-character budget, spec §7.3. Keep in sync with the spec table. */
namespace CharacterBudget
{
	constexpr int32 MaxTriangles = 100000;
	constexpr int32 MaxSections = 12;
	constexpr int32 MaxDrawCalls = 24;
	constexpr int32 MaxBones = 160;
	constexpr int64 MaxTextureMemoryHighBytes = 400ll * 1024 * 1024;
	constexpr int64 MaxTextureMemoryLowBytes = 150ll * 1024 * 1024;
}

/**
 * Render cost of one character, compared against the per-character budget (spec §7.3, NFR-005).
 * Counts LOD0 of every visible static and skeletal mesh component on the actor.
 * UCharacterAssembler::GetStats() will return this once the assembler exists.
 */
struct ADCHARACTER_API FCharacterStats
{
	/** Visible mesh components counted. */
	int32 MeshComponents = 0;
	/** LOD0 triangles over all components. Budget ≤ 100 k. */
	int32 Triangles = 0;
	/** LOD0 render sections over all components (≈ base-pass draw calls without outlines). Budget ≤ 12. */
	int32 Sections = 0;
	/** Highest LOD index currently rendered by a skinned component (-1 if none). */
	int32 RenderedLOD = -1;
	/** Triangles of the LODs currently rendered (skinned: predicted LOD, static: LOD0). */
	int32 RenderedTriangles = 0;
	/** Number of LODs of the skinned meshes (minimum over components; spec §7.3 asks for 2). */
	int32 LODCount = 0;
	/** Bones of the largest skeleton on the actor. Budget ≤ 160. */
	int32 Bones = 0;
	/** Resident memory of unique textures used by the components' materials. Budget ≤ 400 MB (High). */
	int64 TextureMemoryBytes = 0;

	/** Collects stats from Actor. Allocates; call on events or a slow timer, not every frame. */
	static FCharacterStats FromActor(const AActor* Actor);
};
