#include "BodySliders.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
}

BEGIN_DEFINE_SPEC(FBodySlidersSpec, "AttiresDesire.Character.BodySliders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FBodySlidersSpec)

void FBodySlidersSpec::Define()
{
	Describe("MorphWeights (spec §5.2)", [this]()
	{
		It("is neutral at 0.5", [this]()
		{
			TestEqual(TEXT("min"), BodySliders::MorphWeights(0.5f).X, 0.f);
			TestEqual(TEXT("max"), BodySliders::MorphWeights(0.5f).Y, 0.f);
		});
		It("drives only the min morph below 0.5", [this]()
		{
			TestEqual(TEXT("0 -> min 1"), BodySliders::MorphWeights(0.f).X, 1.f);
			TestEqual(TEXT("0.25 -> min 0.5"), BodySliders::MorphWeights(0.25f).X, 0.5f);
			TestEqual(TEXT("0.25 -> max 0"), BodySliders::MorphWeights(0.25f).Y, 0.f);
		});
		It("drives only the max morph above 0.5", [this]()
		{
			TestEqual(TEXT("1 -> max 1"), BodySliders::MorphWeights(1.f).Y, 1.f);
			TestEqual(TEXT("0.75 -> max 0.5"), BodySliders::MorphWeights(0.75f).Y, 0.5f);
			TestEqual(TEXT("0.75 -> min 0"), BodySliders::MorphWeights(0.75f).X, 0.f);
		});
		It("clamps out-of-range values", [this]()
		{
			TestEqual(TEXT("-1 -> min 1"), BodySliders::MorphWeights(-1.f).X, 1.f);
			TestEqual(TEXT("2 -> max 1"), BodySliders::MorphWeights(2.f).Y, 1.f);
		});
	});

	Describe("DT_BodySliders on SK_BodyA", [this]()
	{
		It("maps weight, chest and height to morphs the body has", [this]()
		{
			const UDataTable* Table = LoadObject<UDataTable>(nullptr, SlidersPath);
			const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, BodyPath);
			if (!TestNotNull(TEXT("DT_BodySliders"), Table) || !TestNotNull(TEXT("SK_BodyA"), Mesh))
			{
				return;
			}
			TestTrue(TEXT("Row struct"), Table->GetRowStruct() == FBodySliderRow::StaticStruct());
			for (const TCHAR* Id : { TEXT("weight"), TEXT("chest"), TEXT("height") })
			{
				const FBodySliderRow* Row = Table->FindRow<FBodySliderRow>(Id, TEXT("test"), false);
				if (!TestNotNull(FString::Printf(TEXT("row %s"), Id), Row))
				{
					continue;
				}
				TestEqual(FString::Printf(TEXT("%s min morph name"), Id), Row->MinMorph, FName(FString(Id) + TEXT("_min")));
				TestEqual(FString::Printf(TEXT("%s max morph name"), Id), Row->MaxMorph, FName(FString(Id) + TEXT("_max")));
				TestNotNull(FString::Printf(TEXT("%s min morph on mesh"), Id), Mesh->FindMorphTarget(Row->MinMorph));
				TestNotNull(FString::Printf(TEXT("%s max morph on mesh"), Id), Mesh->FindMorphTarget(Row->MaxMorph));
				TestEqual(FString::Printf(TEXT("%s default"), Id), Row->DefaultValue, 0.5f);
				TestFalse(FString::Printf(TEXT("%s display name"), Id), Row->DisplayName.IsEmpty());
			}
		});

		It("sets morph weights on a component", [this]()
		{
			const UDataTable* Table = LoadObject<UDataTable>(nullptr, SlidersPath);
			USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, BodyPath);
			if (!Table || !Mesh)
			{
				AddError(TEXT("Assets missing"));
				return;
			}
			UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADBodySlidersTestWorld"));
			AActor* Actor = World->SpawnActor<AActor>();
			USkeletalMeshComponent* Comp = NewObject<USkeletalMeshComponent>(Actor);
			Comp->SetSkeletalMesh(Mesh);
			Actor->SetRootComponent(Comp);
			Comp->RegisterComponent();

			const FBodySliderRow* Row = Table->FindRow<FBodySliderRow>(TEXT("weight"), TEXT("test"));
			TestTrue(TEXT("Apply"), Row && BodySliders::Apply(Comp, *Row, 0.9f));
			if (Row)
			{
				TestEqual(TEXT("max weight"), Comp->GetMorphTarget(Row->MaxMorph), 0.8f, 1e-4f);
				TestEqual(TEXT("min weight"), Comp->GetMorphTarget(Row->MinMorph), 0.f, 1e-4f);
				FBodySliderRow Missing = *Row;
				Missing.MaxMorph = TEXT("does_not_exist");
				AddExpectedError(TEXT("missing on"), EAutomationExpectedErrorFlags::Contains, 1);
				TestFalse(TEXT("Apply fails for missing morphs"), BodySliders::Apply(Comp, Missing, 0.9f));
			}
			World->DestroyWorld(false);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
