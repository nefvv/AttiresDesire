#include "Components/SkeletalMeshComponent.h"
#include "CreatorLookSubsystem.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "ToonLook.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FCreatorLookSpec, "AttiresDesire.Game.Look",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	AActor* Actor = nullptr;
	USkeletalMeshComponent* Mesh = nullptr;
	UToonLookSettings* Settings = nullptr;
	UCreatorLookSubsystem* Look = nullptr;
	TArray<UMaterialInterface*> Originals;
END_DEFINE_SPEC(FCreatorLookSpec)

void FCreatorLookSpec::Define()
{
	It("names variants for files and logs", [this]()
	{
		FLookVariant V;
		V.Shading = ECharacterShading::ToonMaterial;
		V.Outline = ECharacterOutline::InvertedHull;
		V.AntiAliasing = ELookAntiAliasing::TAA;
		TestEqual(TEXT("Name"), V.ToString(), FString(TEXT("toonA_hull_taa")));
	});

	Describe("on the base body", [this]()
	{
		BeforeEach([this]()
		{
			Settings = LoadObject<UToonLookSettings>(nullptr, TEXT("/Game/AttiresDesire/Materials/Toon/DA_ToonLook.DA_ToonLook"));
			USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA"));
			if (!TestNotNull(TEXT("DA_ToonLook (Scripts/Editor/create_toon_materials.py)"), Settings) || !TestNotNull(TEXT("SK_BodyA"), Body))
			{
				return;
			}
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADLookTestWorld"));
			Actor = World->SpawnActor<AActor>();
			Mesh = NewObject<USkeletalMeshComponent>(Actor, TEXT("Body"));
			Mesh->SetSkeletalMeshAsset(Body);
			Actor->SetRootComponent(Mesh);
			Mesh->RegisterComponent();
			Originals.Reset();
			for (int32 I = 0; I < Mesh->GetNumMaterials(); ++I)
			{
				Originals.Add(Mesh->GetMaterial(I));
			}
			Look = World->GetSubsystem<UCreatorLookSubsystem>();
			Look->SetActorTargets(Actor, { Mesh }, Settings);
		});
		AfterEach([this]()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
			World = nullptr;
			Look = nullptr;
		});

		It("starts with the D16 default look: toon A, inverted hull, TSR", [this]()
		{
			if (!Look) { return; }
			TestTrue(TEXT("Default variant"), Look->GetVariant() == FLookVariant::Default());
			TestEqual(TEXT("Name"), Look->GetVariant().ToString(), FString(TEXT("toonA_hull_tsr")));
			for (int32 I = 0; I < Mesh->GetNumMaterials(); ++I)
			{
				TestNotNull(*FString::Printf(TEXT("Section %d is a toon instance"), I), Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(I)));
			}
			TestNotNull(TEXT("Hull overlay"), Mesh->GetOverlayMaterial());
		});

		It("switches shading A on and off, keeping each section's color", [this]()
		{
			if (!Look) { return; }
			FLookVariant V;
			V.Shading = ECharacterShading::ToonMaterial;
			Look->SetVariant(V);
			for (int32 I = 0; I < Mesh->GetNumMaterials(); ++I)
			{
				UMaterialInstanceDynamic* Toon = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(I));
				if (!TestNotNull(*FString::Printf(TEXT("Section %d is a toon instance"), I), Toon)) { continue; }
				TestTrue(TEXT("Parent is a toon master"), Toon->Parent == Settings->ToonMaterial || Toon->Parent == Settings->ToonMaterialMasked);
				FLinearColor Source, Copied;
				Originals[I]->GetVectorParameterValue(FHashedMaterialParameterInfo(ToonMaterials::ColorParameter), Source);
				Toon->GetVectorParameterValue(FHashedMaterialParameterInfo(ToonMaterials::ColorParameter), Copied);
				TestTrue(TEXT("Color copied"), Source.Equals(Copied, 1e-4f));
			}
			// Registering again while toon is applied must still find the real originals.
			Look->SetActorTargets(Actor, { Mesh }, Settings);
			V.Shading = ECharacterShading::Lit;
			Look->SetVariant(V);
			for (int32 I = 0; I < Mesh->GetNumMaterials(); ++I)
			{
				TestEqual(*FString::Printf(TEXT("Section %d restored"), I), Mesh->GetMaterial(I), Originals[I]);
			}
		});

		It("sets the hull overlay and the custom stencil for the post-process variants", [this]()
		{
			if (!Look) { return; }
			FLookVariant V;
			V.Outline = ECharacterOutline::InvertedHull;
			Look->SetVariant(V);
			TestNotNull(TEXT("Hull overlay"), Mesh->GetOverlayMaterial());
			TestFalse(TEXT("No custom depth for hull"), Mesh->bRenderCustomDepth);
			V.Outline = ECharacterOutline::PostProcess;
			Look->SetVariant(V);
			TestNull(TEXT("Overlay removed"), Mesh->GetOverlayMaterial());
			TestTrue(TEXT("Custom depth for the post outline"), Mesh->bRenderCustomDepth);
			TestEqual(TEXT("Stencil"), Mesh->CustomDepthStencilValue, Settings->CharacterStencil);
			V.Outline = ECharacterOutline::None;
			V.Shading = ECharacterShading::ToonPostProcess;
			Look->SetVariant(V);
			TestTrue(TEXT("Custom depth for cel shading B"), Mesh->bRenderCustomDepth);
			V.Shading = ECharacterShading::Lit;
			Look->SetVariant(V);
			TestFalse(TEXT("Custom depth off again"), Mesh->bRenderCustomDepth);
		});
	});
}

#endif
