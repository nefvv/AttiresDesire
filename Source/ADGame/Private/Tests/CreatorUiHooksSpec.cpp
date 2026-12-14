#include "CreatorUiHooks.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

/** The seam between the stage (ADGame) and the creator UI (ADUI): camera input blockers (FR-001, spec §8.2). */
BEGIN_DEFINE_SPEC(FCreatorUiHooksSpec, "AttiresDesire.Game.CreatorUiHooks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FCreatorUiHooksSpec)

void FCreatorUiHooksSpec::Define()
{
	It("blocks the camera while any registered blocker says so, and only then", [this]()
	{
		TestFalse(TEXT("nothing registered: not blocked"), CreatorUiHooks::IsCameraInputBlocked());
		bool bA = false, bB = false;
		const FDelegateHandle A = CreatorUiHooks::AddInputBlocker([&bA]() { return bA; });
		const FDelegateHandle B = CreatorUiHooks::AddInputBlocker([&bB]() { return bB; });
		TestFalse(TEXT("both idle"), CreatorUiHooks::IsCameraInputBlocked());
		bB = true;
		TestTrue(TEXT("one blocking is enough"), CreatorUiHooks::IsCameraInputBlocked());
		bB = false;
		bA = true;
		TestTrue(TEXT("the other one"), CreatorUiHooks::IsCameraInputBlocked());
		CreatorUiHooks::RemoveInputBlocker(A);
		TestFalse(TEXT("a removed blocker no longer counts"), CreatorUiHooks::IsCameraInputBlocked());
		CreatorUiHooks::RemoveInputBlocker(B);
		TestFalse(TEXT("all removed"), CreatorUiHooks::IsCameraInputBlocked());
	});
}

#endif
