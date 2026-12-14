#include "CreatorLookTest.h"

#include "ADGameLog.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "CreatorCharacter.h"
#include "CreatorLookSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

namespace
{
	const FName LookTestActorTag(TEXT("ADLookTest"));

	void RemoveLookTest(UWorld* World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(LookTestActorTag))
			{
				if (UCreatorLookSubsystem* Look = World->GetSubsystem<UCreatorLookSubsystem>())
				{
					Look->RemoveActor(*It);
				}
				It->Destroy();
			}
		}
	}

	void SpawnLookTest(UWorld* World, USkeletalMesh* Mesh)
	{
		const UCreatorLookTestSettings* Settings = GetDefault<UCreatorLookTestSettings>();
		FVector Origin = FVector::ZeroVector;
		for (TActorIterator<ACreatorCharacter> It(World); It; ++It)
		{
			Origin = It->GetActorLocation();
			break;
		}
		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		ASkeletalMeshActor* Actor = World->SpawnActor<ASkeletalMeshActor>(Origin + Settings->Offset, FRotator(0.f, Settings->Yaw, 0.f), Params);
		Actor->Tags.Add(LookTestActorTag);
		USkeletalMeshComponent* Component = Actor->GetSkeletalMeshComponent();
		Component->SetSkeletalMeshAsset(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (UCreatorLookSubsystem* Look = World->GetSubsystem<UCreatorLookSubsystem>())
		{
			Look->SetActorTargets(Actor, { Component }, nullptr); // look settings come from the creator character
		}
		UE_LOG(LogADGame, Display, TEXT("ad.LookTest: %s spawned at %s."), *Mesh->GetName(), *Actor->GetActorLocation().ToCompactString());
	}

	void LookTestCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || !World->IsGameWorld())
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.LookTest: play only."));
			return;
		}
		RemoveLookTest(World);
		if (Args.Num() == 1 && Args[0].Equals(TEXT("off"), ESearchCase::IgnoreCase))
		{
			return;
		}
		const TSoftObjectPtr<USkeletalMesh> Mesh = GetDefault<UCreatorLookTestSettings>()->Mesh;
		if (Mesh.IsNull())
		{
			UE_LOG(LogADGame, Warning, TEXT("ad.LookTest: no mesh configured ([/Script/ADGame.CreatorLookTestSettings] in DefaultGame.ini)."));
			return;
		}
		TWeakObjectPtr<UWorld> WeakWorld(World);
		UAssetManager::GetStreamableManager().RequestAsyncLoad(Mesh.ToSoftObjectPath(), FStreamableDelegate::CreateLambda([WeakWorld, Mesh]()
		{
			USkeletalMesh* Loaded = Mesh.Get();
			if (!WeakWorld.IsValid() || !Loaded)
			{
				UE_LOG(LogADGame, Warning, TEXT("ad.LookTest: %s not available (look-test content is not cooked)."), *Mesh.ToString());
				return;
			}
			SpawnLookTest(WeakWorld.Get(), Loaded);
		}));
	}

	FAutoConsoleCommandWithWorldAndArgs GLookTest(TEXT("ad.LookTest"),
		TEXT("Anime-face look test for the toon comparison: 'ad.LookTest on' spawns the configured test mesh next to the character, 'ad.LookTest off' removes it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LookTestCommand));
}
