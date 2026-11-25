#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CreatorGameMode.generated.h"

/** Game mode of L_CreatorStage: camera rig pawn, creator controller and stats HUD. */
UCLASS()
class ADGAME_API ACreatorGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ACreatorGameMode();
};
