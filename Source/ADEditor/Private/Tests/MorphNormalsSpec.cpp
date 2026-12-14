#include "Animation/MorphTarget.h"
#include "BodySliders.h"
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
	FResult Check(const USkeletalMesh* Mesh, const TArray<TPair<FName, float>>& Stack);

	FResult Check(const USkeletalMesh* Mesh, FName Morph, float Weight)
	{
		return Check(Mesh, { { Morph, Weight } });
	}

	/** Same for a stack of morphs applied together (a slider value drives up to two morphs of one side, spec §5.2 two-stage). */
	FResult Check(const USkeletalMesh* Mesh, const TArray<TPair<FName, float>>& Stack)
	{
		FResult Result;
		const FSkeletalMeshLODModel& Model = Mesh->GetImportedModel()->LODModels[0];
		for (const TPair<FName, float>& Entry : Stack)
		{
			if (!Mesh->FindMorphTarget(Entry.Key))
			{
				return Result;
			}
		}
		TArray<FSoftSkinVertex> Vertices;
		Model.GetVertices(Vertices);
		TArray<FVector3f> Positions;
		Positions.SetNum(Vertices.Num());
		for (int32 I = 0; I < Vertices.Num(); ++I)
		{
			Positions[I] = Vertices[I].Position;
		}
		struct FBlended
		{
			FVector3f Position = FVector3f::ZeroVector;
			FVector3f Normal = FVector3f::ZeroVector;
		};
		TMap<int32, FBlended> Deltas;
		for (const TPair<FName, float>& Entry : Stack)
		{
			for (const FMorphTargetDelta& Delta : Mesh->FindMorphTarget(Entry.Key)->GetMorphTargetDeltas(0))
			{
				if (Positions.IsValidIndex(Delta.SourceIdx) && Entry.Value != 0.f)
				{
					Positions[Delta.SourceIdx] += Delta.PositionDelta * Entry.Value;
					FBlended& Blended = Deltas.FindOrAdd(Delta.SourceIdx);
					Blended.Position += Delta.PositionDelta * Entry.Value;
					Blended.Normal += Delta.TangentZDelta * Entry.Value;
				}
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

		for (const TPair<int32, FBlended>& Entry : Deltas)
		{
			const FSoftSkinVertex& Vertex = Vertices[Entry.Key];
			const FVector3f GeometricNormal = Geometric(Entry.Key);
			const FVector3f Rendered = (FVector3f(Vertex.TangentZ) + Entry.Value.Normal).GetSafeNormal();
			if (GeometricNormal.IsNearlyZero() || Entry.Value.Position.Size() < 0.05f)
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
	const TCHAR* Meshes[] = {
		TEXT("/Game/AttiresDesire/Characters/Base/BodyA/SK_BodyA.SK_BodyA"),
		TEXT("/Game/AttiresDesire/Items/Top/top_tank_01/SK_Top_Tank01.SK_Top_Tank01"),
	};

	It("renders morph normals that match the morphed body and top at full and half weight", [this, Meshes]()
	{
		for (const TCHAR* Path : Meshes)
		{
			const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, Path);
			if (!TestNotNull(Path, Mesh))
			{
				continue;
			}
			for (const FName Morph : { FName("chest_max"), FName("chest_max_half"), FName("chest_min"), FName("weight_max"), FName("weight_min"),
				FName("muscle_max"), FName("muscle_min"), FName("hips_max"), FName("hips_min") })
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

	// Two-stage chest (spec §5.2, M0 known issue): the in-between chest values blend normals over half the rotation.
	It("two-stage chest: the in-between normals under the breast are closer to the surface than with a single stage", [this, Meshes]()
	{
		for (const TCHAR* Path : Meshes)
		{
			const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, Path);
			if (!TestNotNull(Path, Mesh))
			{
				continue;
			}
			// Slider 0.625 and 0.75 and 0.875 on the max side: single stage = chest_max at weight 2V-1; two stages = BodySliders::StagedWeights.
			const bool bBody = Path == Meshes[0];
			float WorstSingle = 0.f;
			float WorstStaged = 0.f;
			for (const float V : { 0.625f, 0.75f, 0.875f })
			{
				const MorphNormalsTest::FResult Single = MorphNormalsTest::Check(Mesh, { { FName("chest_max"), 2.f * V - 1.f } });
				const FStagedMorphWeights W = BodySliders::StagedWeights(V, false, true);
				const MorphNormalsTest::FResult Staged = MorphNormalsTest::Check(Mesh, { { FName("chest_max_half"), W.MaxHalf }, { FName("chest_max"), W.Max } });
				AddInfo(FString::Printf(TEXT("%s chest slider %.3f: single stage max %.0f deg (%d > 60 deg, %d > 90 deg), two stages max %.0f deg (%d > 60 deg, %d > 90 deg)"),
					*Mesh->GetName(), V, Single.MaxDegrees, Single.Over60, Single.Over90, Staged.MaxDegrees, Staged.Over60, Staged.Over90));
				WorstSingle = FMath::Max(WorstSingle, Single.MaxDegrees);
				WorstStaged = FMath::Max(WorstStaged, Staged.MaxDegrees);
				TestEqual(*FString::Printf(TEXT("%s chest %.3f: no normal > 90 deg off with two stages"), *Mesh->GetName(), V), Staged.Over90, 0);
				if (bBody)
				{
					TestTrue(*FString::Printf(TEXT("%s chest %.3f: two stages are not worse than one (%.0f vs %.0f deg)"), *Mesh->GetName(), V, Staged.MaxDegrees, Single.MaxDegrees),
						Staged.MaxDegrees <= Single.MaxDegrees + 1.f);
				}
			}
			AddInfo(FString::Printf(TEXT("%s: worst in-between chest normal error %.0f deg single stage -> %.0f deg two stages"), *Mesh->GetName(), WorstSingle, WorstStaged));
			if (bBody)
			{
				// The body is exact: the half-way stage must clearly cut the in-between error (M0: 50 deg at slider 0.75 under the breast).
				TestTrue(*FString::Printf(TEXT("%s: two stages cut the worst in-between error (%.0f -> %.0f deg)"), *Mesh->GetName(), WorstSingle, WorstStaged), WorstStaged <= 0.6f * WorstSingle);
			}
			else
			{
				// Items carry the transfer's own error (their normals sit at ~50 deg at full chest weight, single or two stages): stay under the M0 bound of 62 deg.
				TestTrue(*FString::Printf(TEXT("%s: in-between chest normals with two stages stay within the M0 bound (%.0f deg <= 62)"), *Mesh->GetName(), WorstStaged), WorstStaged <= 62.f);
			}
		}
	});
}

#endif
