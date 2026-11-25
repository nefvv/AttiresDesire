#include "CreatorGameMode.h"

#include "CreatorCameraRig.h"
#include "CreatorHUD.h"
#include "CreatorPlayerController.h"

ACreatorGameMode::ACreatorGameMode()
{
	DefaultPawnClass = ACreatorCameraRig::StaticClass();
	PlayerControllerClass = ACreatorPlayerController::StaticClass();
	HUDClass = ACreatorHUD::StaticClass();
}
