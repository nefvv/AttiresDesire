#pragma once

#include "CoreMinimal.h"
#include "ItemRules.h"

class UItemDefinition;
class USkeletalMesh;

/** Asset side of the item validators (spec §10.4): loads the mesh, measures it and applies ItemRules. */
namespace ItemValidation
{
	/** All UItemDefinitions under /Game/AttiresDesire/Items (loaded synchronously: editor and commandlets only). */
	ADEDITOR_API TArray<UItemDefinition*> LoadAllDefinitions();

	/** LOD0 triangles / sections, bones, LOD count and texture memory of an item mesh. */
	ADEDITOR_API FItemStats MeasureMesh(const USkeletalMesh& Mesh);

	/**
	 * Every rule for one item: fields, naming, mesh budgets, LODs, bones and morph names against the base body, hidden regions,
	 * stale recorded stats, and the catalog-wide rules of ItemRules::CheckCatalog that concern this item.
	 * `All` is the whole catalog (LoadAllDefinitions()).
	 */
	ADEDITOR_API TArray<FItemProblem> ValidateDefinition(UItemDefinition& Item, const TArray<UItemDefinition*>& All);

	/** Catalog-wide problems on their own (export commandlet). */
	ADEDITOR_API TArray<FItemProblem> ValidateCatalog(const TArray<UItemDefinition*>& All);
}
