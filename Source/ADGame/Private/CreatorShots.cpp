#include "CreatorShots.h"

#include "ADGameLog.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "TextureResource.h"

namespace CreatorShots
{
	FString DefaultPath(const FString& Name)
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"), TEXT("Creator"), Name + TEXT(".png")));
	}

	bool Capture(UWorld* World, const FBox& Body, const FView& View, const FString& File, FIntPoint Size, const FPostProcessSettings* PostProcess)
	{
		if (!World || !Body.IsValid || Size.X <= 0 || Size.Y <= 0)
		{
			return false;
		}
		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		AActor* Camera = World->SpawnActor<AActor>(Params);
		USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(Camera, TEXT("ShotCapture"));
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(Camera);
		Target->RenderTargetFormat = RTF_RGBA8_SRGB;
		Target->InitAutoFormat(Size.X, Size.Y);
		Target->UpdateResourceImmediate(true);
		Capture->TextureTarget = Target;
		Capture->CaptureSource = View.bWorldNormal ? ESceneCaptureSource::SCS_Normal : ESceneCaptureSource::SCS_FinalColorLDR;
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->FOVAngle = 30.f;
		if (PostProcess)
		{
			Capture->PostProcessSettings = *PostProcess;
		}
		Camera->SetRootComponent(Capture);
		Capture->RegisterComponent();

		// FOVAngle is horizontal; derive the vertical half-angle from the image aspect.
		const float Height = Body.GetSize().Z;
		const FVector Focus(Body.GetCenter().X, Body.GetCenter().Y, Body.Min.Z + View.FocusFraction * Height);
		const float TanHalfVertical = FMath::Tan(FMath::DegreesToRadians(0.5f * Capture->FOVAngle)) * (static_cast<float>(Size.Y) / Size.X);
		const float Distance = 0.5f * View.FramedFraction * Height / TanHalfVertical;
		const FVector Eye = Focus + FRotator(0.f, View.Yaw, 0.f).Vector() * Distance + FVector(0.f, 0.f, View.ElevationFraction * Height);
		Camera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
		Capture->CaptureScene();

		TArray<FColor> Pixels;
		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		const bool bRead = Resource && Resource->ReadPixels(Pixels) && Pixels.Num() == Size.X * Size.Y;
		Camera->Destroy();
		if (!bRead)
		{
			UE_LOG(LogADGame, Warning, TEXT("CreatorShots: could not read back %s."), *File);
			return false;
		}
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = 255;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		return FImageUtils::SaveImageByExtension(*File, FImageView(Pixels.GetData(), Size.X, Size.Y));
	}
}
