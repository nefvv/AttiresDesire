#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace MorphNormalsTest
{
	struct FResult
	{
		int32 Checked = 0;
		int32 Over60 = 0;
		int32 Over90 = 0;
		float MaxDegrees = 0.f;
		FVector3f WorstPosition = FVector3f::ZeroVector;
	};

	/**
	 * Compares, for every vertex a morph moves, the normal the GPU renders at Weight (base normal +
	 * Weight * normal delta, normalized: morph normals blend linearly) with the normal of the morphed
	 * geometry at that weight (area-weighted face normals, positions welded across UV/section seams).
	 */
	FResult Check(const USkeletalMesh* Mesh, FName Morph, float Weight)
	{
		FResult Result;
		const UMorphTarget* Target = Mesh->FindMorphTarget(Morph);
		const FSkeletalMeshLODModel& Model = Mesh->GetImportedModel()->LODModels[0];
		if (!Target)
		{
			return Result;
		}
		TArray<FSoftSkinVertex> Vertices;
		Model.GetVertices(Vertices);
		TArray<FVector3f> Positions;
		Positions.SetNum(Vertices.Num());
		for (int32 I = 0; I < Vertices.Num(); ++I)
		{
			Positions[I] = Vertices[I].Position;
		}
		TMap<int32, const FMorphTargetDelta*> Deltas;
		for (const FMorphTargetDelta& Delta : Target->GetMorphTargetDeltas(0))
		{
			if (Positions.IsValidIndex(Delta.SourceIdx))
			{
				Positions[Delta.SourceIdx] += Delta.PositionDelta * Weight;
				Deltas.Add(Delta.SourceIdx, &Delta);
			}
		}

		// Area-weighted face normals per vertex, then summed over the vertices at the same position that
		// belong to the same smoothing group (base normals within ~45 degrees): UV seams split vertices
		// of one smooth surface, while hard edges (e.g. an item's flat rim) must stay separate.
		TArray<FVector3f> FaceSum;
		FaceSum.SetNumZeroed(Vertices.Num());
		for (int32 I = 0; I + 2 < Model.IndexBuffer.Num(); I += 3)
		{
			const uint32 A = Model.IndexBuffer[I], B = Model.IndexBuffer[I + 1], C = Model.IndexBuffer[I + 2];
			// Unreal winding: (C - A) x (B - A) points outwards for front faces.
			const FVector3f FaceNormal = FVector3f::CrossProduct(Positions[C] - Positions[A], Positions[B] - Positions[A]);
			FaceSum[A] += FaceNormal;
			FaceSum[B] += FaceNormal;
			FaceSum[C] += FaceNormal;
		}
		auto Key = [](const FVector3f& P) { return FIntVector(FMath::RoundToInt(P.X * 100.f), FMath::RoundToInt(P.Y * 100.f), FMath::RoundToInt(P.Z * 100.f)); };
		TMap<FIntVector, TArray<int32>> SamePosition;
		for (int32 I = 0; I < Vertices.Num(); ++I)
		{
			SamePosition.FindOrAdd(Key(Vertices[I].Position)).Add(I);
		}
		auto Geometric = [&](int32 V)
		{
			FVector3f Sum = FVector3f::ZeroVector;
			const FVector3f BaseN = FVector3f(Vertices[V].TangentZ).GetSafeNormal();
			for (const int32 U : SamePosition.FindRef(Key(Vertices[V].Position)))
			{
				if (FVector3f::DotProduct(BaseN, FVector3f(Vertices[U].TangentZ).GetSafeNormal()) > 0.7f)
				{
					Sum += FaceSum[U];
				}
			}
			return Sum.GetSafeNormal();
		};

		for (const TPair<int32, const FMorphTargetDelta*>& Entry : Deltas)
		{
			const FSoftSkinVertex& Vertex = Vertices[Entry.Key];
			const FVector3f GeometricNormal = Geometric(Entry.Key);
			const FVector3f Rendered = (FVector3f(Vertex.TangentZ) + Entry.Value->TangentZDelta * Weight).GetSafeNormal();
			if (GeometricNormal.IsNearlyZero() || Entry.Value->PositionDelta.Size() < 0.05f)
			{
				continue; // only vertices that move noticeably
			}
			++Result.Checked;
			const float Degrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector3f::DotProduct(GeometricNormal, Rendered), -1.f, 1.f)));
			Result.Over60 += Degrees > 60.f ? 1 : 0;
			Result.Over90 += Degrees > 90.f ? 1 : 0;
			if (Degrees > Result.MaxDegrees)
			{
				Result.MaxDegrees = Degrees;
				Result.WorstPosition = Vertex.Position;
			}
		}
		return Result;
	}
}

BEGIN_DEFINE_SPEC(FMorphNormalsSpec, "AttiresDesire.Editor.MorphNormals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FMorphNormalsSpec)

void FMorphNormalsSpec::Define()
{
	It("renders morph normals that match the morphed body and top at full and half weight", [this]()
	{
		const TCHAR* Meshes[] = {
			TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA"),
			TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/SK_Top_Tank01.SK_Top_Tank01"),
		};
		for (const TCHAR* Path : Meshes)
		{
			const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, Path);
			if (!TestNotNull(Path, Mesh))
			{
				continue;
			}
			for (const FName Morph : { FName("chest_max"), FName("chest_min"), FName("weight_max"), FName("weight_min") })
			{
				for (const float Weight : { 1.f, 0.5f })
				{
					const MorphNormalsTest::FResult R = MorphNormalsTest::Check(Mesh, Morph, Weight);
					AddInfo(FString::Printf(TEXT("%s %s @%.1f: %d vertices, max %.0f deg at %s, %d > 60 deg, %d > 90 deg"), *Mesh->GetName(), *Morph.ToString(), Weight,
						R.Checked, R.MaxDegrees, *R.WorstPosition.ToString(), R.Over60, R.Over90));
					// A normal off by more than 90 degrees faces away from the surface: renders black / inverted (M0 chest bug).
					TestEqual(*FString::Printf(TEXT("%s %s @%.1f: vertices with normals > 90 deg off the surface"), *Mesh->GetName(), *Morph.ToString(), Weight), R.Over90, 0);
				}
			}
		}
	});
}

#endif
