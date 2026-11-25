#include "Animation/MorphTarget.h"
#include "Animation/Skeleton.h"
#include "BodyAnimInstance.h"
#include "BodySliders.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Rendering/SkeletalMeshRenderData.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
}

BEGIN_DEFINE_SPEC(FBodySlidersSpec, "AttiresDesire.Character.BodySliders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	USkeletalMeshComponent* Comp = nullptr;
	const UDataTable* Table = nullptr;
	USkeletalMesh* Mesh = nullptr;

	/** Evaluates the pose synchronously (no tick function -> no parallel evaluation). */
	void Evaluate()
	{
		Comp->TickAnimation(0.f, false);
		Comp->RefreshBoneTransforms(nullptr);
	}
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

	Describe("BoneScale (D31)", [this]()
	{
		It("maps 0 / 0.5 / 1 to MinScale / 1 / MaxScale, linear in between", [this]()
		{
			FBodySliderRow Row;
			Row.Driver = EBodySliderDriver::BoneScale;
			Row.MinScale = 0.9f;
			Row.MaxScale = 1.1f;
			TestEqual(TEXT("0"), BodySliders::BoneScale(Row, 0.f), 0.9f, 1e-5f);
			TestEqual(TEXT("0.25"), BodySliders::BoneScale(Row, 0.25f), 0.95f, 1e-5f);
			TestEqual(TEXT("0.5"), BodySliders::BoneScale(Row, 0.5f), 1.f, 1e-5f);
			TestEqual(TEXT("0.75"), BodySliders::BoneScale(Row, 0.75f), 1.05f, 1e-5f);
			TestEqual(TEXT("1"), BodySliders::BoneScale(Row, 1.f), 1.1f, 1e-5f);
			TestEqual(TEXT("clamped"), BodySliders::BoneScale(Row, 3.f), 1.1f, 1e-5f);
		});
	});

	Describe("SK_BodyA with DT_BodySliders", [this]()
	{
		BeforeEach([this]()
		{
			Table = LoadObject<UDataTable>(nullptr, SlidersPath);
			Mesh = LoadObject<USkeletalMesh>(nullptr, BodyPath);
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADBodySlidersTestWorld"));
			AActor* Actor = World->SpawnActor<AActor>();
			Comp = NewObject<USkeletalMeshComponent>(Actor);
			Comp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			Comp->SetAnimInstanceClass(UBodyAnimInstance::StaticClass());
			Comp->SetSkeletalMesh(Mesh);
			Actor->SetRootComponent(Comp);
			Comp->RegisterComponent();
		});

		AfterEach([this]()
		{
			World->DestroyWorld(false);
			World = nullptr;
			Comp = nullptr;
		});

		It("maps weight and chest to morphs and height to a bone scale", [this]()
		{
			if (!TestNotNull(TEXT("DT_BodySliders"), Table) || !TestNotNull(TEXT("SK_BodyA"), Mesh))
			{
				return;
			}
			TestTrue(TEXT("Row struct"), Table->GetRowStruct() == FBodySliderRow::StaticStruct());
			for (const TCHAR* Id : { TEXT("weight"), TEXT("chest") })
			{
				const FBodySliderRow* Row = Table->FindRow<FBodySliderRow>(Id, TEXT("test"), false);
				if (!TestNotNull(FString::Printf(TEXT("row %s"), Id), Row))
				{
					continue;
				}
				TestTrue(FString::Printf(TEXT("%s is a morph slider"), Id), Row->Driver == EBodySliderDriver::MorphTargets);
				TestNotNull(FString::Printf(TEXT("%s min morph on mesh"), Id), Mesh->FindMorphTarget(Row->MinMorph));
				TestNotNull(FString::Printf(TEXT("%s max morph on mesh"), Id), Mesh->FindMorphTarget(Row->MaxMorph));
				TestEqual(FString::Printf(TEXT("%s default"), Id), Row->DefaultValue, 0.5f);
				TestFalse(FString::Printf(TEXT("%s display name"), Id), Row->DisplayName.IsEmpty());
			}

			const FBodySliderRow* Height = Table->FindRow<FBodySliderRow>(TEXT("height"), TEXT("test"), false);
			if (!TestNotNull(TEXT("row height"), Height))
			{
				return;
			}
			TestTrue(TEXT("height is a bone-scale slider"), Height->Driver == EBodySliderDriver::BoneScale);
			TestTrue(TEXT("ScaleBone exists"), Mesh->GetRefSkeleton().FindBoneIndex(Height->ScaleBone) != INDEX_NONE);
			TestEqual(TEXT("ScaleBone is the skeleton root (feet stay grounded)"), Mesh->GetRefSkeleton().FindBoneIndex(Height->ScaleBone), 0);
			for (const FName& Keep : Height->KeepSizeBones)
			{
				TestTrue(FString::Printf(TEXT("keep-size bone %s exists"), *Keep.ToString()), Mesh->GetRefSkeleton().FindBoneIndex(Keep) != INDEX_NONE);
			}
			// D29 range 1.45-1.80 m around the 1.591 m neutral.
			TestEqual(TEXT("MinScale ~ 1.45 / 1.591"), Height->MinScale, 0.913f, 0.01f);
			TestEqual(TEXT("MaxScale ~ 1.79 / 1.591"), Height->MaxScale, 1.126f, 0.01f);
			TestNull(TEXT("no height_min morph any more"), Mesh->FindMorphTarget(TEXT("height_min")));
			TestNull(TEXT("no height_max morph any more"), Mesh->FindMorphTarget(TEXT("height_max")));
		});

		It("has render bounds that cover the body (physics asset matches the bind pose)", [this]()
		{
			Comp->UpdateBounds();
			const FBox Box = Comp->Bounds.GetBox();
			AddInfo(FString::Printf(TEXT("component bounds %s"), *Box.ToString()));
			TestTrue(TEXT("bounds reach the head (> 150 cm)"), Box.Max.Z > 150.0);
			TestTrue(TEXT("bounds reach the feet (< 10 cm)"), Box.Min.Z < 10.0);
			TestTrue(TEXT("bounds not absurdly large (< 400 cm tall)"), Box.GetSize().Z < 400.0);
			TestNotNull(TEXT("physics asset"), Mesh ? Mesh->GetPhysicsAsset() : nullptr);
		});

		It("sets morph weights on a component", [this]()
		{
			const FBodySliderRow* Row = Table ? Table->FindRow<FBodySliderRow>(TEXT("weight"), TEXT("test")) : nullptr;
			if (!TestNotNull(TEXT("weight row"), Row))
			{
				return;
			}
			TestTrue(TEXT("Apply"), BodySliders::Apply(Comp, *Row, 0.9f));
			TestEqual(TEXT("max weight"), Comp->GetMorphTarget(Row->MaxMorph), 0.8f, 1e-4f);
			TestEqual(TEXT("min weight"), Comp->GetMorphTarget(Row->MinMorph), 0.f, 1e-4f);
			FBodySliderRow Missing = *Row;
			Missing.MaxMorph = TEXT("does_not_exist");
			AddExpectedError(TEXT("missing on"), EAutomationExpectedErrorFlags::Contains, 1);
			TestFalse(TEXT("Apply fails for missing morphs"), BodySliders::Apply(Comp, Missing, 0.9f));
		});

		It("scales the skeleton from the feet and keeps the head size", [this]()
		{
			const FBodySliderRow* Row = Table ? Table->FindRow<FBodySliderRow>(TEXT("height"), TEXT("test")) : nullptr;
			if (!TestNotNull(TEXT("height row"), Row) || !TestNotNull(TEXT("anim instance"), Cast<UBodyAnimInstance>(Comp->GetAnimInstance())))
			{
				return;
			}
			const FName Head = Row->KeepSizeBones.Num() > 0 ? Row->KeepSizeBones[0] : NAME_None;

			Evaluate();
			const FVector NeutralHead = Comp->GetBoneLocation(Head, EBoneSpaces::ComponentSpace);
			const FVector NeutralRoot = Comp->GetBoneLocation(Row->ScaleBone, EBoneSpaces::ComponentSpace);

			TestTrue(TEXT("Apply max"), BodySliders::Apply(Comp, *Row, 1.f));
			Evaluate();
			const FVector TallHead = Comp->GetBoneLocation(Head, EBoneSpaces::ComponentSpace);
			TestEqual(TEXT("root stays at the feet"), Comp->GetBoneLocation(Row->ScaleBone, EBoneSpaces::ComponentSpace).Z, NeutralRoot.Z, 0.01);
			TestEqual(TEXT("head moves up by MaxScale"), TallHead.Z / NeutralHead.Z, static_cast<double>(Row->MaxScale), 0.005);
			const int32 HeadIndex = Comp->GetBoneIndex(Head);
			TestEqual(TEXT("head keeps its size"), Comp->GetComponentSpaceTransforms()[HeadIndex].GetScale3D().Z, 1.0, 1e-3);
			TestEqual(TEXT("pelvis scales with the body"),
				Comp->GetComponentSpaceTransforms()[Comp->GetBoneIndex(TEXT("pelvis"))].GetScale3D().Z, static_cast<double>(Row->MaxScale), 1e-3);

			TestTrue(TEXT("Apply min"), BodySliders::Apply(Comp, *Row, 0.f));
			Evaluate();
			TestEqual(TEXT("head moves down by MinScale"), Comp->GetBoneLocation(Head, EBoneSpaces::ComponentSpace).Z / NeutralHead.Z, static_cast<double>(Row->MinScale), 0.005);

			TestTrue(TEXT("Apply neutral"), BodySliders::Apply(Comp, *Row, 0.5f));
			Evaluate();
			TestEqual(TEXT("neutral again"), Comp->GetBoneLocation(Head, EBoneSpaces::ComponentSpace).Z, NeutralHead.Z, 0.01);
		});

		It("fails for a bone-scale row without a body anim instance", [this]()
		{
			const FBodySliderRow* Row = Table ? Table->FindRow<FBodySliderRow>(TEXT("height"), TEXT("test")) : nullptr;
			if (!TestNotNull(TEXT("height row"), Row))
			{
				return;
			}
			Comp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			AddExpectedError(TEXT("needs a UBodyAnimInstance"), EAutomationExpectedErrorFlags::Contains, 1);
			TestFalse(TEXT("Apply"), BodySliders::Apply(Comp, *Row, 1.f));
		});
	});

	Describe("SK_BodyA skeleton", [this]()
	{
		It("has unit scale on every reference bone, in mesh and skeleton asset", [this]()
		{
			const USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, BodyPath);
			if (!TestNotNull(TEXT("SK_BodyA"), Body) || !TestNotNull(TEXT("skeleton"), Body->GetSkeleton()))
			{
				return;
			}
			auto CheckPose = [this](const TCHAR* What, const FReferenceSkeleton& Ref)
			{
				for (int32 Index = 0; Index < Ref.GetRawBoneNum(); ++Index)
				{
					const FVector Scale = Ref.GetRawRefBonePose()[Index].GetScale3D();
					if (!Scale.Equals(FVector::OneVector, 1e-3))
					{
						AddError(FString::Printf(TEXT("%s: bone %s has scale %s"), What, *Ref.GetBoneName(Index).ToString(), *Scale.ToString()));
					}
				}
			};
			CheckPose(TEXT("mesh"), Body->GetRefSkeleton());
			CheckPose(TEXT("skeleton asset"), Body->GetSkeleton()->GetReferenceSkeleton());
			const int32 Pelvis = Body->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(TEXT("pelvis"));
			TestTrue(TEXT("skeleton asset in centimeters (pelvis ~83 cm above Root)"),
				Pelvis != INDEX_NONE && Body->GetSkeleton()->GetReferenceSkeleton().GetRefBonePose()[Pelvis].GetTranslation().Size() > 50.0);
		});
	});

	Describe("SK_BodyA LODs (spec §7.3)", [this]()
	{
		It("has LOD1 at ~50 % triangles with the slider morphs", [this]()
		{
			USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, BodyPath);
			const FSkeletalMeshRenderData* RenderData = Body ? Body->GetResourceForRendering() : nullptr;
			if (!TestNotNull(TEXT("render data"), RenderData))
			{
				return;
			}
			if (!TestEqual(TEXT("LOD count"), RenderData->LODRenderData.Num(), 2))
			{
				return;
			}
			const double Lod0 = RenderData->LODRenderData[0].GetTotalFaces();
			const double Lod1 = RenderData->LODRenderData[1].GetTotalFaces();
			AddInfo(FString::Printf(TEXT("LOD0 %.0f tris, LOD1 %.0f tris (%.1f %%)"), Lod0, Lod1, 100.0 * Lod1 / Lod0));
			TestTrue(TEXT("LOD1 is 45-55 % of LOD0"), Lod1 >= 0.45 * Lod0 && Lod1 <= 0.55 * Lod0);
			const FSkeletalMeshLODInfo* Lod1Info = Body->GetLODInfo(1);
			TestTrue(TEXT("LOD1 only for small screen sizes (creator stays on LOD0)"), Lod1Info && Lod1Info->ScreenSize.Default <= 0.35f);
			for (const TCHAR* Name : { TEXT("weight_min"), TEXT("weight_max"), TEXT("chest_min"), TEXT("chest_max") })
			{
				const UMorphTarget* Morph = Body->FindMorphTarget(Name);
				TestTrue(FString::Printf(TEXT("%s has LOD1 data"), Name), Morph && Morph->HasDataForLOD(1));
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
