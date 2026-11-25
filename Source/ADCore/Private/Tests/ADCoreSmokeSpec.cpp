#include "ADCoreLog.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FADCoreSmokeSpec, "AttiresDesire.Core.Smoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FADCoreSmokeSpec)

void FADCoreSmokeSpec::Define()
{
	Describe("Module", [this]()
	{
		It("is loaded", [this]()
		{
			TestTrue(TEXT("ADCore module loaded"), FModuleManager::Get().IsModuleLoaded(TEXT("ADCore")));
		});

		It("has its log category", [this]()
		{
			TestEqual(TEXT("Log category name"), LogADCore.GetCategoryName(), FName(TEXT("LogADCore")));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
