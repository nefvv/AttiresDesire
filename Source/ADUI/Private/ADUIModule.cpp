#include "ADUILog.h"
#include "CreatorCharacter.h"
#include "CreatorHUD.h"
#include "CreatorScreen.h"
#include "CreatorUiHooks.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogADUI);

namespace
{
	/** Shows the creator screen when the stage HUD starts (ADGame cannot reference ADUI, so it announces itself through CreatorUiHooks). */
	class FADUIModule : public FDefaultModuleImpl
	{
	public:
		virtual void StartupModule() override
		{
			BeginHandle = CreatorUiHooks::OnHudBeginPlay().AddRaw(this, &FADUIModule::OnHudBegin);
			EndHandle = CreatorUiHooks::OnHudEndPlay().AddRaw(this, &FADUIModule::OnHudEnd);
		}

		virtual void ShutdownModule() override
		{
			CreatorUiHooks::OnHudBeginPlay().Remove(BeginHandle);
			CreatorUiHooks::OnHudEndPlay().Remove(EndHandle);
		}

	private:
		void OnHudBegin(ACreatorHUD* Hud)
		{
			APlayerController* PC = Hud ? Hud->GetOwningPlayerController() : nullptr;
			UWorld* World = Hud ? Hud->GetWorld() : nullptr;
			if (!PC || !World)
			{
				return;
			}
			for (TActorIterator<ACreatorCharacter> It(World); It; ++It)
			{
				if (UCreatorScreen* Screen = UCreatorScreen::Open(PC, *It))
				{
					Screens.Add(Hud, Screen);
				}
				return;
			}
			UE_LOG(LogADUI, Warning, TEXT("Creator screen: no CreatorCharacter in this world."));
		}

		void OnHudEnd(ACreatorHUD* Hud)
		{
			TWeakObjectPtr<UCreatorScreen> Screen;
			if (Screens.RemoveAndCopyValue(Hud, Screen) && Screen.IsValid())
			{
				Screen->Close();
			}
		}

		FDelegateHandle BeginHandle;
		FDelegateHandle EndHandle;
		TMap<TWeakObjectPtr<ACreatorHUD>, TWeakObjectPtr<UCreatorScreen>> Screens;
	};
}

IMPLEMENT_MODULE(FADUIModule, ADUI);
