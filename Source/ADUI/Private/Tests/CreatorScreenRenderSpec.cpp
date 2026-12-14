#include "CreatorUiTestWorld.h"

#include "ADWidgets.h"
#include "CharacterApply.h"
#include "Components/DirectionalLightComponent.h"
#include "CreatorScreen.h"
#include "CreatorShots.h"
#include "CreatorViewModel.h"
#include "Engine/DirectionalLight.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "Slate/WidgetRenderer.h"
#include "RenderingThread.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

namespace CreatorUiRender
{
	const FIntPoint ShotSize(1600, 900);

	/** Draws the screen's Slate tree into a render target and returns its pixels (straight alpha). */
	bool RenderWidget(UCreatorScreen& Screen, TArray<FColor>& OutPixels)
	{
		FWidgetRenderer Renderer(/*bUseGammaCorrection*/ false, /*bClearTarget*/ true);
		Renderer.SetIsPrepassNeeded(true);
		UTextureRenderTarget2D* Target = Renderer.DrawWidget(Screen.TakeWidget(), FVector2D(ShotSize.X, ShotSize.Y));
		if (!Target)
		{
			return false;
		}
		FlushRenderingCommands();
		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		return Resource && Resource->ReadPixels(OutPixels);
	}

	/** Scene capture (PNG) with the UI over it, saved as File. */
	bool Composite(const FString& SceneFile, const TArray<FColor>& Ui, const FString& File)
	{
		FImage Scene;
		if (!FImageUtils::LoadImage(*SceneFile, Scene))
		{
			return false;
		}
		FImage Bgra;
		Scene.CopyTo(Bgra, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		if (Bgra.SizeX != ShotSize.X || Bgra.SizeY != ShotSize.Y || Ui.Num() != ShotSize.X * ShotSize.Y)
		{
			return false;
		}
		FColor* Out = reinterpret_cast<FColor*>(Bgra.RawData.GetData());
		for (int32 I = 0; I < Ui.Num(); ++I)
		{
			const FColor& Src = Ui[I];
			const int32 A = Src.A;
			Out[I].R = static_cast<uint8>((Src.R * A + Out[I].R * (255 - A)) / 255);
			Out[I].G = static_cast<uint8>((Src.G * A + Out[I].G * (255 - A)) / 255);
			Out[I].B = static_cast<uint8>((Src.B * A + Out[I].B * (255 - A)) / 255);
			Out[I].A = 255;
		}
		TArray64<uint8> Png;
		FImageView View(Bgra);
		return FImageUtils::CompressImage(Png, TEXT("png"), View) && FFileHelper::SaveArrayToFile(Png, *File);
	}

	/** Number of UI pixels that are not fully transparent, in a column range (fractions of the width). */
	int32 CountUiPixels(const TArray<FColor>& Ui, float FromX, float ToX)
	{
		int32 Count = 0;
		for (int32 Y = 0; Y < ShotSize.Y; ++Y)
		{
			for (int32 X = static_cast<int32>(FromX * ShotSize.X); X < static_cast<int32>(ToX * ShotSize.X); ++X)
			{
				Count += Ui[Y * ShotSize.X + X].A > 8 ? 1 : 0;
			}
		}
		return Count;
	}
}

/** Screenshots of the creator screen over the stage (spec §8.2), saved under Saved/Screenshots/CreatorUI/ for review. */
BEGIN_DEFINE_SPEC(FCreatorScreenRenderSpec, "AttiresDesire.Render.CreatorUI",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FCreatorUiTestWorld Stage;
	UCreatorScreen* Screen = nullptr;
	FPostProcessSettings PostProcess;
	FString OutDir;
	void Settle(int32 Frames, TFunction<void()> Then);
	void Shoot(const FString& Name);
END_DEFINE_SPEC(FCreatorScreenRenderSpec)

void FCreatorScreenRenderSpec::Settle(int32 Frames, TFunction<void()> Then)
{
	TSharedRef<int32> Left = MakeShared<int32>(Frames);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Left, Then](float)
	{
		if (Stage.World)
		{
			Stage.World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
		if (--*Left > 0)
		{
			return true;
		}
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		Then();
		return false;
	}));
}

void FCreatorScreenRenderSpec::Shoot(const FString& Name)
{
	const FString Scene = FPaths::Combine(OutDir, Name + TEXT("_scene.png"));
	if (!CreatorShots::CaptureFrom(Stage.World, Stage.Rig->GetActorLocation(), Stage.Rig->GetActorRotation(), Stage.Rig->GetHorizontalFov(), Scene, CreatorUiRender::ShotSize, &PostProcess))
	{
		AddError(FString::Printf(TEXT("could not capture %s"), *Name));
		return;
	}
	TArray<FColor> Ui;
	if (!TestTrue(TEXT("the screen renders into a target"), CreatorUiRender::RenderWidget(*Screen, Ui)))
	{
		return;
	}
	TestTrue(*FString::Printf(TEXT("%s: UI pixels on the right 35 percent (the panel)"), *Name), CreatorUiRender::CountUiPixels(Ui, 0.66f, 1.f) > 20000);
	TestTrue(*FString::Printf(TEXT("%s: the view area stays clear of the panel (center column)"), *Name), CreatorUiRender::CountUiPixels(Ui, 0.30f, 0.60f) < 2000);
	TestTrue(*FString::Printf(TEXT("%s: composite saved"), *Name), CreatorUiRender::Composite(Scene, Ui, FPaths::Combine(OutDir, Name + TEXT(".png"))));
	IFileManager::Get().Delete(*Scene);
}

void FCreatorScreenRenderSpec::Define()
{
	LatentIt("renders the creator screen over the stage: body tab, a dragged slider, and the hair region view", FTimespan::FromSeconds(600), [this](const FDoneDelegate& Done)
	{
		if (!Stage.Setup(*this, TEXT("ADUiScreenRenderWorld"))) { Stage.TearDown(); Done.Execute(); return; }
		ADirectionalLight* Key = Stage.World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-40.f, -135.f, 0.f));
		CastChecked<UDirectionalLightComponent>(Key->GetLightComponent())->SetIntensity(4.f);
		ADirectionalLight* Fill = Stage.World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-15.f, 120.f, 0.f));
		CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetIntensity(2.5f);
		CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent())->SetCastShadows(false);
		Key->DispatchBeginPlay();
		Fill->DispatchBeginPlay();
		PostProcess.bOverride_AutoExposureMethod = true;
		PostProcess.AutoExposureMethod = AEM_Manual;
		PostProcess.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		PostProcess.AutoExposureApplyPhysicalCameraExposure = false;
		PostProcess.bOverride_AutoExposureBias = true;
		PostProcess.AutoExposureBias = 0.f;
		PostProcess.bOverride_MotionBlurAmount = true;
		PostProcess.MotionBlurAmount = 0.f;
		OutDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"), TEXT("CreatorUI"));
		IFileManager::Get().MakeDirectory(*OutDir, true);

		Stage.WhenIdle(FDoneDelegate::CreateLambda([this, Done]()
		{
			Screen = CreateWidget<UCreatorScreen>(Stage.World, UCreatorScreen::StaticClass());
			Screen->AddToRoot();
			UCreatorViewModel* Model = NewObject<UCreatorViewModel>(Screen);
			Model->Initialize(Stage.Character, Stage.Controller);
			Screen->Setup(Model);
			FCharacterData Data = Model->GetData();
			Data.Hair.Style = TEXT("hair_short_01");
			Data.Outfit.Top.Id = TEXT("top_tank_01");
			Model->ApplyEdit(TEXT("outfit"), Data);
			Stage.Rig->ApplyPreset(ECreatorCameraPreset::Full, /*bInstant*/ true);
			Stage.WhenIdle(FDoneDelegate::CreateLambda([this, Done, Model]()
			{
				Settle(8, [this, Done, Model]()
				{
					{
						UADButton* B = Screen->GetPresetButton(ECreatorCameraPreset::Full);
						const FSlateBrush Brush = B->GetStyle() ? B->GetStyle()->NormalBase : FSlateBrush();
						AddInfo(FString::Printf(TEXT("DEBUG style=%s brush drawas=%d tint=%s size=%s"), B->GetStyle() ? *B->GetStyle()->GetName() : TEXT("null"), (int32)Brush.DrawAs, *Brush.TintColor.GetSpecifiedColor().ToString(), *Brush.GetImageSize().ToString()));
					}
					Shoot(TEXT("creator_body_tab"));
					Screen->GetBodySliders()[0]->HandleCaptureBegin();
					Screen->GetBodySliders()[0]->HandleValueChanged(0.82f);
					Screen->GetBodySliders()[1]->HandleValueChanged(0.25f);
					Screen->GetBodySliders()[0]->HandleCaptureEnd();
					Settle(4, [this, Done, Model]()
					{
						Shoot(TEXT("creator_body_tab_sliders_changed"));
						Stage.Controller->SelectRegion(TEXT("hair"));
						Stage.Rig->Tick(0.5f);
						Settle(6, [this, Done]()
						{
							Shoot(TEXT("creator_hair_region"));
							Screen->Close();
							Screen->RemoveFromRoot();
							Screen = nullptr;
							Stage.TearDown();
							Done.Execute();
						});
					});
				});
			}));
		}));
	});
}

#endif
