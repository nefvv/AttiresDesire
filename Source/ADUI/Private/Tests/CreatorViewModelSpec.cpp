#include "CreatorUiTestWorld.h"

#include "CharacterDataJson.h"
#include "CreatorViewModel.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

/** View model of the creator screen (spec §8.3): apply, dirty flag, delegates, edit steps, categories. */
BEGIN_DEFINE_SPEC(FCreatorViewModelSpec, "AttiresDesire.UI.CreatorViewModel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FCreatorUiTestWorld Stage;
	UCreatorViewModel* Model = nullptr;
END_DEFINE_SPEC(FCreatorViewModelSpec)

void FCreatorViewModelSpec::Define()
{
	LatentIt("slider changes apply this frame without a Mutable rebuild, set the dirty flag and notify", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Stage.Setup(*this, TEXT("ADUiViewModelWorld"))) { Stage.TearDown(); Done.Execute(); return; }
		Stage.WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			Model = NewObject<UCreatorViewModel>(GetTransientPackage());
			Model->AddToRoot();
			Model->Initialize(Stage.Character, Stage.Controller);
			TestFalse(TEXT("clean after initialize"), Model->IsDirty());

			int32 DataChanges = 0, DirtyChanges = 0;
			bool bLastDirty = false;
			Model->OnDataChanged.AddLambda([&DataChanges](const FCharacterData&) { ++DataChanges; });
			Model->OnDirtyChanged.AddLambda([&DirtyChanges, &bLastDirty](bool bDirty) { ++DirtyChanges; bLastDirty = bDirty; });

			const int32 UpdatesBefore = Stage.Character->GetAssembler()->GetUpdateCount();
			TestFalse(TEXT("unknown slider is refused"), Model->SetBodySlider(TEXT("no_such_slider"), 0.3f));
			TestTrue(TEXT("weight"), Model->SetBodySlider(TEXT("weight"), 0.8f));
			TestEqual(TEXT("character slider is set in the same call"), Stage.Character->GetBodySlider(TEXT("weight")), 0.8f);
			TestEqual(TEXT("morph weight_max = 2*0.8-1"), Stage.Character->GetBodyMesh()->GetMorphTarget(TEXT("weight_max")), 0.6f, 1e-4f);
			for (int32 I = 0; I < 30; ++I)
			{
				Model->SetBodySlider(TEXT("height"), 0.2f + 0.02f * I);
			}
			TestEqual(TEXT("height"), Stage.Character->GetBodySlider(TEXT("height")), 0.2f + 0.02f * 29, 1e-5f);
			TestEqual(TEXT("no Mutable rebuild for 31 slider changes"), Stage.Character->GetAssembler()->GetUpdateCount(), UpdatesBefore);
			TestFalse(TEXT("assembler not busy"), Stage.Character->GetAssembler()->IsBusy());
			TestTrue(TEXT("dirty"), Model->IsDirty());
			TestEqual(TEXT("dirty broadcast once"), DirtyChanges, 1);
			TestTrue(TEXT("dirty = true"), bLastDirty);
			TestEqual(TEXT("one data change per applied change"), DataChanges, 31);
			TestEqual(TEXT("the view model holds the value"), Model->GetBodySlider(TEXT("height")), 0.2f + 0.02f * 29, 1e-5f);

			Model->ResetBodySlider(TEXT("weight"));
			Model->ResetBodySlider(TEXT("height"));
			TestEqual(TEXT("reset goes to the row default"), Stage.Character->GetBodySlider(TEXT("weight")), 0.5f);
			TestFalse(TEXT("back to the untouched data: not dirty"), Model->IsDirty());
			TestEqual(TEXT("dirty broadcast again"), DirtyChanges, 2);

			Model->SetBodySlider(TEXT("muscle"), 0.9f);
			Model->MarkSaved();
			TestFalse(TEXT("saved state is clean"), Model->IsDirty());
			Model->RemoveFromRoot();
			Model->Shutdown();
			Stage.TearDown();
			Done.Execute();
		}));
	});

	LatentIt("a drag is one edit step, single changes are steps of their own, restore is none", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Stage.Setup(*this, TEXT("ADUiViewModelStepsWorld"))) { Stage.TearDown(); Done.Execute(); return; }
		Stage.WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			Model = NewObject<UCreatorViewModel>(GetTransientPackage());
			Model->AddToRoot();
			Model->Initialize(Stage.Character, Stage.Controller);
			TArray<FCreatorEditStep> Steps;
			Model->OnEditCommitted.AddLambda([&Steps](const FCreatorEditStep& Step) { Steps.Add(Step); });

			Model->BeginEdit(TEXT("body.hips"));
			TestTrue(TEXT("editing"), Model->IsEditing());
			for (int32 I = 1; I <= 12; ++I)
			{
				Model->SetBodySlider(TEXT("hips"), 0.5f + 0.03f * I);
			}
			Model->BeginEdit(TEXT("nested"));
			Model->SetBodySlider(TEXT("hips"), 0.9f);
			Model->EndEdit();
			TestEqual(TEXT("nothing committed while the drag runs"), Steps.Num(), 0);
			Model->EndEdit();
			TestFalse(TEXT("not editing"), Model->IsEditing());
			if (TestEqual(TEXT("the drag is one step"), Steps.Num(), 1))
			{
				TestEqual(TEXT("kind"), Steps[0].Kind, FName(TEXT("body.hips")));
				TestFalse(TEXT("before: untouched"), Steps[0].Before.Body.Contains(TEXT("hips")));
				TestEqual(TEXT("after: final value"), Steps[0].After.Body.FindRef(TEXT("hips")), 0.9f);
			}

			Model->BeginEdit(TEXT("empty"));
			Model->EndEdit();
			TestEqual(TEXT("an edit without change is no step"), Steps.Num(), 1);

			Model->SetBodySlider(TEXT("chest"), 0.7f);
			if (TestEqual(TEXT("a single change is a step"), Steps.Num(), 2))
			{
				TestTrue(TEXT("transaction ids increase"), Steps[1].TransactionId > Steps[0].TransactionId);
			}
			const FCharacterData Before = Steps[1].Before;
			Model->RestoreData(Before); // undo
			TestEqual(TEXT("restore applies to the character"), Stage.Character->GetBodySlider(TEXT("chest")), 0.5f);
			TestEqual(TEXT("restore is not a step"), Steps.Num(), 2);
			Model->RemoveFromRoot();
			Model->Shutdown();
			Stage.TearDown();
			Done.Execute();
		}));
	});

	LatentIt("categories are enabled by catalog content, not by name", FTimespan::FromSeconds(120), [this](const FDoneDelegate& Done)
	{
		if (!Stage.Setup(*this, TEXT("ADUiViewModelCategoriesWorld"))) { Stage.TearDown(); Done.Execute(); return; }
		Stage.WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			Model = NewObject<UCreatorViewModel>(GetTransientPackage());
			Model->AddToRoot();
			Model->Initialize(Stage.Character, Stage.Controller);
			TMap<FName, bool> Enabled;
			TArray<FName> Order;
			for (const FCreatorCategory& C : Model->GetCategories())
			{
				Enabled.Add(C.Id, C.bEnabled);
				Order.Add(C.Id);
				TestFalse(*FString::Printf(TEXT("%s has a label"), *C.Id.ToString()), C.Label.IsEmpty());
			}
			TestEqual(TEXT("nine categories in spec order"), Order, TArray<FName>({ "body", "skin", "face", "eyes", "hair", "outfit", "accessories", "makeup", "pose" }));
			for (const FName& On : { FName("body"), FName("skin"), FName("eyes"), FName("hair"), FName("outfit") })
			{
				TestTrue(*FString::Printf(TEXT("%s enabled"), *On.ToString()), Enabled.FindRef(On));
			}
			for (const FName& Off : { FName("face"), FName("accessories"), FName("makeup"), FName("pose") })
			{
				TestFalse(*FString::Printf(TEXT("%s disabled: no content in M1"), *Off.ToString()), Enabled.FindRef(Off));
				TestFalse(TEXT("a disabled category cannot be opened"), Model->SelectCategory(Off));
			}
			TestEqual(TEXT("body is open by default"), Model->GetSelectedCategory(), FName("body"));
			int32 Changes = 0;
			Model->OnCategoryChanged.AddLambda([&Changes](FName, FName) { ++Changes; });
			Model->StepCategory(+1);
			TestEqual(TEXT("next tab skips nothing here: skin"), Model->GetSelectedCategory(), FName("skin"));
			Model->StepCategory(+1);
			TestEqual(TEXT("next enabled tab skips disabled face: eyes"), Model->GetSelectedCategory(), FName("eyes"));
			Model->StepCategory(-1);
			TestEqual(TEXT("previous: skin"), Model->GetSelectedCategory(), FName("skin"));
			TestEqual(TEXT("category notifications"), Changes, 3);
			Model->SelectCategory(FName("outfit"));
			Model->StepCategory(+1);
			TestEqual(TEXT("wraps around past the disabled tail to body"), Model->GetSelectedCategory(), FName("body"));
			Model->RemoveFromRoot();
			Model->Shutdown();
			Stage.TearDown();
			Done.Execute();
		}));
	});
}

#endif
