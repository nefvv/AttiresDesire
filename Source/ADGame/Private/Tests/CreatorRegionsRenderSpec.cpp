#include "BodyRegions.h"
#include "CharacterApply.h"
#include "CharacterAssembler.h"
#include "Components/DirectionalLightComponent.h"
#include "Containers/Ticker.h"
#include "CreatorCameraRig.h"
#include "CreatorCharacter.h"
#include "CreatorPlayerController.h"
#include "CreatorShots.h"
#include "Engine/DataTable.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "ItemDefinition.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "ToonLook.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

namespace RegionsRenderTest
{
	const TCHAR* BodyPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA");
	const TCHAR* SlidersPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodySliders.DT_BodySliders");
	const TCHAR* RegionsPath = TEXT("/Game/AttiresDesire/Characters/Base/BodyA/DT_BodyRegions.DT_BodyRegions");
	const TCHAR* ObjectPath = TEXT("/Game/AttiresDesire/Characters/Base/CO_Character.CO_Character");
	const TCHAR* LookPath = TEXT("/Game/AttiresDesire/Materials/Toon/DA_ToonLook.DA_ToonLook");
	const TCHAR* ItemPaths[] = {
		TEXT("/Game/AttiresDesire/Items/Hair/hair_short_01/DA_hair_short_01.DA_hair_short_01"),
		TEXT("/Game/AttiresDesire/Items/Hair/hair_ponytail_01/DA_hair_ponytail_01.DA_hair_ponytail_01"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/DA_top_tank_01.DA_top_tank_01"),
	};
	const FIntPoint ShotSize(1280, 720);

	bool Load(const FString& File, FImage& Out)
	{
		FImage Loaded;
		if (!FImageUtils::LoadImage(*File, Loaded))
		{
			return false;
		}
		Loaded.CopyTo(Out, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		return true;
	}

	struct FDiff
	{
		int32 Changed = 0;
		int32 MinY = MAX_int32, MaxY = -1;
		TArray<int32> RowCounts;
		int32 CountOutside(int32 FromRow, int32 ToRow) const
		{
			int32 N = 0;
			for (int32 Y = 0; Y < RowCounts.Num(); ++Y)
			{
				N += (Y < FromRow || Y > ToRow) ? RowCounts[Y] : 0;
			}
			return N;
		}
		/** Mean of the red-minus-blue change over the changed pixels (positive = warmer: the highlight tints towards warm). */
		double MeanWarming = 0.0;
	};

	/** Pixels whose color differs by more than 12 in any channel (the capture's film grain stays below). */
	FDiff Compare(const FImage& A, const FImage& B)
	{
		FDiff Out;
		if (A.SizeX != B.SizeX || A.SizeY != B.SizeY)
		{
			Out.Changed = -1;
			return Out;
		}
		const FColor* PA = reinterpret_cast<const FColor*>(A.RawData.GetData());
		const FColor* PB = reinterpret_cast<const FColor*>(B.RawData.GetData());
		double Sum = 0.0;
		Out.RowCounts.SetNumZeroed(A.SizeY);
		for (int32 Y = 0; Y < A.SizeY; ++Y)
		{
			for (int32 X = 0; X < A.SizeX; ++X)
			{
				const FColor& C0 = PA[Y * A.SizeX + X];
				const FColor& C1 = PB[Y * A.SizeX + X];
				if (FMath::Abs(C0.R - C1.R) > 12 || FMath::Abs(C0.G - C1.G) > 12 || FMath::Abs(C0.B - C1.B) > 12)
				{
					++Out.Changed;
					++Out.RowCounts[Y];
					Out.MinY = FMath::Min(Out.MinY, Y);
					Out.MaxY = FMath::Max(Out.MaxY, Y);
					Sum += (C1.R - C0.R) - (C1.B - C0.B);
				}
			}
		}
		Out.MeanWarming = Out.Changed > 0 ? Sum / Out.Changed : 0.0;
		return Out;
	}
}

/** Screenshots and pixel checks of the region hover highlight and the region focus views (FR-010), with the default toon look (D16). */
BEGIN_DEFINE_SPEC(FCreatorRegionsRenderSpec, "AttiresDesire.Render.CreatorRegions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	UWorld* World = nullptr;
	ACreatorCharacter* Character = nullptr;
	ACreatorCameraRig* Rig = nullptr;
	ACreatorPlayerController* Controller = nullptr;
	FPostProcessSettings PostProcess;
	FString OutDir;

	bool Setup();
	void TearDown();
	void WhenIdle(const FDoneDelegate& Done);
	void Settle(int32 Frames, TFunction<void()> Then);
	bool Shoot(const FString& Name);
END_DEFINE_SPEC(FCreatorRegionsRenderSpec)

bool FCreatorRegionsRenderSpec::Setup()
{
	USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, RegionsRenderTest::BodyPath);
	UDataTable* Sliders = LoadObject<UDataTable>(nullptr, RegionsRenderTest::SlidersPath);
	UDataTable* Regions = LoadObject<UDataTable>(nullptr, RegionsRenderTest::RegionsPath);
	UObject* CharacterObject = LoadObject<UObject>(nullptr, RegionsRenderTest::ObjectPath);
	UToonLookSettings* Look = LoadObject<UToonLookSettings>(nullptr, RegionsRenderTest::LookPath);
	TArray<UItemDefinition*> Items;
	for (const TCHAR* Path : RegionsRenderTest::ItemPaths)
	{
		if (UItemDefinition* Item = LoadObject<UItemDefinition>(nullptr, Path))
		{
			Items.Add(Item);
		}
	}
	if (!TestNotNull(TEXT("SK_BodyA"), Body) || !TestNotNull(TEXT("DT_BodySliders"), Sliders) || !TestNotNull(TEXT("DT_BodyRegions"), Regions)
		|| !TestNotNull(TEXT("CO_Character"), CharacterObject) || !TestNotNull(TEXT("DA_ToonLook"), Look) || !TestEqual(TEXT("Items"), Items.Num(), 3))
	{
		return false;
	}
	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ADCreatorRegionsRenderTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	ADirectionalLight* Key = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-40.f, -135.f, 0.f));
	CastChecked<UDirectionalLightComponent>(Key->GetLightComponent())->SetIntensity(4.f);
	ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-15.f, 120.f, 0.f));
	CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetIntensity(2.5f);
	CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetCastShadows(false);

	Character = World->SpawnActor<ACreatorCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	Character->SetBody(Body, Sliders);
	Character->SetBodyRegions(Regions);
	Character->SetItemSetup(CharacterObject, Items);
	Character->SetLookSettings(Look);
	Rig = World->SpawnActor<ACreatorCameraRig>(FVector(500, 0, 100), FRotator::ZeroRotator);
	Controller = World->SpawnActor<ACreatorPlayerController>();

	PostProcess.bOverride_AutoExposureMethod = true;
	PostProcess.AutoExposureMethod = AEM_Manual;
	PostProcess.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PostProcess.AutoExposureApplyPhysicalCameraExposure = false;
	PostProcess.bOverride_AutoExposureBias = true;
	PostProcess.AutoExposureBias = 0.f;
	PostProcess.bOverride_MotionBlurAmount = true;
	PostProcess.MotionBlurAmount = 0.f;

	for (AActor* Actor : { static_cast<AActor*>(Key), static_cast<AActor*>(Fill), static_cast<AActor*>(Character) })
	{
		Actor->DispatchBeginPlay();
	}
	Rig->SetSubject(Character);
	Controller->Possess(Rig);
	OutDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"), TEXT("CreatorRegions"));
	IFileManager::Get().MakeDirectory(*OutDir, true);
	return true;
}

void FCreatorRegionsRenderSpec::TearDown()
{
	if (World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	World = nullptr;
	Character = nullptr;
	Rig = nullptr;
	Controller = nullptr;
}

void FCreatorRegionsRenderSpec::WhenIdle(const FDoneDelegate& Done)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Done](float)
	{
		if (Character && Character->GetAssembler() && Character->GetAssembler()->IsBusy())
		{
			return true;
		}
		Done.Execute();
		return false;
	}));
}

void FCreatorRegionsRenderSpec::Settle(int32 Frames, TFunction<void()> Then)
{
	TSharedRef<int32> Left = MakeShared<int32>(Frames);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Left, Then](float)
	{
		if (World)
		{
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
		if (--*Left > 0)
		{
			return true;
		}
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		if (World)
		{
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
		Then();
		return false;
	}));
}

/** The view of the creator rig as it is now. */
bool FCreatorRegionsRenderSpec::Shoot(const FString& Name)
{
	const FString File = FPaths::Combine(OutDir, Name + TEXT(".png"));
	if (!CreatorShots::CaptureFrom(World, Rig->GetActorLocation(), Rig->GetActorRotation(), Rig->GetHorizontalFov(), File, RegionsRenderTest::ShotSize, &PostProcess))
	{
		AddError(FString::Printf(TEXT("could not capture %s"), *Name));
		return false;
	}
	return true;
}

void FCreatorRegionsRenderSpec::Define()
{
	LatentIt("hover highlight tints only its region; every region focus view is captured", FTimespan::FromSeconds(600), [this](const FDoneDelegate& Done)
	{
		if (!Setup()) { TearDown(); Done.Execute(); return; }
		WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			FCharacterData Data = Character->ReadCharacterData();
			Data.Hair.Style = TEXT("hair_short_01");
			Data.Outfit.Top.Id = TEXT("top_tank_01");
			Character->ApplyCharacterData(Data, FOnCharacterApplied::CreateLambda([this, Done](const FCharacterApplyResult&)
			{
				WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
				{
					Rig->ApplyPreset(ECreatorCameraPreset::Full, /*bInstant*/ true);
					Settle(8, [this, Done]()
					{
						using namespace RegionsRenderTest;
						if (!Shoot(TEXT("full_baseline"))) { TearDown(); Done.Execute(); return; }
						FImage Baseline;
						if (!TestTrue(TEXT("baseline loads"), Load(FPaths::Combine(OutDir, TEXT("full_baseline.png")), Baseline))) { TearDown(); Done.Execute(); return; }

						// Rows of the 720 p shot (top = 0) each region's highlight must stay inside, with margin for the capsule radius and the camera's elevation.
						struct FCase { const TCHAR* Region; float MinFraction; float MaxFraction; bool bFromFocus = false; };
						const FCase Cases[] = {
							{ TEXT("face"), 0.0f, 0.30f }, { TEXT("hair"), 0.0f, 0.35f }, { TEXT("torso"), 0.10f, 0.62f },
							{ TEXT("arms"), 0.10f, 0.65f }, { TEXT("legs"), 0.38f, 0.98f }, { TEXT("feet"), 0.0f, 1.0f, true },
						};
						TSharedRef<int32> Index = MakeShared<int32>(0);
						TSharedRef<TFunction<void()>> Next = MakeShared<TFunction<void()>>();
						TSharedRef<FImage> BaselineImage = MakeShared<FImage>(MoveTemp(Baseline));
						*Next = [this, Done, Index, Next, BaselineImage, Cases]()
						{
							using namespace RegionsRenderTest;
							if (*Index >= UE_ARRAY_COUNT(Cases))
							{
								// Highlight off again: the image is the baseline's.
								Controller->SetHoveredRegion(NAME_None);
								Settle(4, [this, Done, BaselineImage]()
								{
									using namespace RegionsRenderTest;
									Shoot(TEXT("full_off_again"));
									FImage Again;
									if (TestTrue(TEXT("off-again loads"), Load(FPaths::Combine(OutDir, TEXT("full_off_again.png")), Again)))
									{
										const FDiff Diff = Compare(*BaselineImage, Again);
										TestTrue(*FString::Printf(TEXT("highlight off leaves the baseline image (%d pixels differ)"), Diff.Changed), Diff.Changed >= 0 && Diff.Changed < 50);
									}
									TearDown();
									Done.Execute();
								});
								return;
							}
							const FCase Case = Cases[*Index];
							Rig->ApplyPreset(ECreatorCameraPreset::Full, true);
							if (Case.bFromFocus)
							{
								// Tiny regions (bare feet at 720 p full view) are compared in their own focus view against that view without hover.
								Controller->SelectRegion(Case.Region);
								Rig->Tick(0.5f);
							}
							Settle(Case.bFromFocus ? 4 : 0, [this, Done, Index, Next, BaselineImage, Case]()
							{
								using namespace RegionsRenderTest;
								TSharedRef<FImage> Reference = BaselineImage;
								if (Case.bFromFocus)
								{
									Shoot(FString::Printf(TEXT("focus_base_%s"), Case.Region));
									FImage Ref;
									Load(FPaths::Combine(OutDir, FString::Printf(TEXT("focus_base_%s.png"), Case.Region)), Ref);
									Reference = MakeShared<FImage>(MoveTemp(Ref));
								}
								Controller->SetHoveredRegion(Case.Region);
								Settle(4, [this, Done, Index, Next, Reference, Case]()
								{
								using namespace RegionsRenderTest;
								const FString Name = FString::Printf(TEXT("hover_%s"), Case.Region);
								if (Shoot(Name))
								{
									FImage Hovered;
									if (TestTrue(*FString::Printf(TEXT("%s loads"), *Name), Load(FPaths::Combine(OutDir, Name + TEXT(".png")), Hovered)))
									{
										const FDiff Diff = Compare(*Reference, Hovered);
										TestTrue(*FString::Printf(TEXT("%s: the highlight changes pixels (%d)"), *Name, Diff.Changed), Diff.Changed > (Case.bFromFocus ? 100 : 300));
										TestTrue(*FString::Printf(TEXT("%s: and tints them warm (mean red-blue change %.1f)"), *Name, Diff.MeanWarming), Diff.MeanWarming > 0.0);
										const int32 FromRow = static_cast<int32>((Case.MinFraction - 0.02f) * Hovered.SizeY), ToRow = static_cast<int32>((Case.MaxFraction + 0.02f) * Hovered.SizeY);
										const int32 Outside = Diff.CountOutside(FromRow, ToRow);
										TestTrue(*FString::Printf(TEXT("%s: only inside its rows (%d of %d changed pixels outside rows %d..%d)"), *Name, Outside, Diff.Changed, FromRow, ToRow), Outside <= 60);
									}
								}
								// Focus view of the same region (the rig's camera after the animated move).
								Controller->SetHoveredRegion(NAME_None);
								Controller->SelectRegion(Case.Region);
								Rig->Tick(0.5f);
								Settle(4, [this, Done, Index, Next, Case]()
								{
									Shoot(FString::Printf(TEXT("focus_%s"), Case.Region));
									Controller->ClearSelection();
									Rig->Tick(0.5f);
									++*Index;
									(*Next)();
								});
							});
							});
						};
						(*Next)();
					});
				}));
			}));
		}));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
