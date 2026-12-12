#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CreatorLookTest.generated.h"

class USkeletalMesh;

/**
 * Anime-face look test for the toon comparison (spec §13 M0, D26): a separate test mesh, not an item.
 * Its content folder /Game/AttiresDesire/LookTest is never cooked (Config/DefaultGame.ini), so in a
 * packaged build `ad.LookTest on` reports that the mesh is missing.
 *
 * Console (play): `ad.LookTest on|off` spawns / removes it next to the creator character.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Creator Look Test"))
class ADGAME_API UCreatorLookTestSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Look-test mesh (soft: loaded on demand, never cooked). */
	UPROPERTY(Config, EditAnywhere, Category = "Look Test", meta = (AllowedClasses = "/Script/Engine.SkeletalMesh"))
	TSoftObjectPtr<USkeletalMesh> Mesh;

	/** Placement relative to the creator character (cm); the stage camera looks along -X. */
	UPROPERTY(Config, EditAnywhere, Category = "Look Test")
	FVector Offset = FVector(0.0, 230.0, 0.0);

	/** Yaw of the mesh so it faces the camera like the character (+X). */
	UPROPERTY(Config, EditAnywhere, Category = "Look Test")
	float Yaw = -90.f;
};
