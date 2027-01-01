#include "Gameplay/Building/NGBuildPlacement.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildSurface.h"
#include "Gameplay/Building/NGBuildSnapGeometry.h"
#include "Gameplay/Building/NGBuiltStructure.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"

namespace
{
	constexpr double BuildReach = 900.;
	constexpr double SurfaceClearance = 0.75;
	constexpr double EdgeSnapRange = 140.;

	double GetSupportDistance(const FBox& Bounds, const FQuat& Rotation, const FVector& Normal)
	{
		return FVector::DotProduct(Bounds.GetExtent(), Rotation.UnrotateVector(Normal).GetAbs());
	}

	FQuat GetBuildRotation(const FVector& GravityUp, const ANGBuiltStructure* SnapTarget, uint8 RotationTicks)
	{
		const double Angle = (RotationTicks % 24) * (UE_DOUBLE_PI / 12.);
		const FVector Up = SnapTarget ? SnapTarget->GetActorUpVector() : GravityUp;
		const FQuat GravityFrame = FQuat::FindBetweenNormals(FVector::UpVector, Up);
		FQuat Base = GravityFrame;
		if (SnapTarget)
		{
			const FQuat TargetRotation = SnapTarget->GetActorQuat();
			const FVector LocalForward = TargetRotation.UnrotateVector(GravityFrame.GetForwardVector());
			const double LocalYaw = FMath::Atan2(LocalForward.Y, LocalForward.X);
			const int32 AlignmentTurns = FMath::RoundToInt(LocalYaw / UE_DOUBLE_HALF_PI);
			Base = TargetRotation * FQuat(FVector::UpVector, AlignmentTurns * UE_DOUBLE_HALF_PI);
		}
		return Base * FQuat(FVector::UpVector, Angle);
	}

	NGBuildSnap::FHull BuildDefinitionHull(const UNGBuildDefinition& Definition, const FTransform& Transform)
	{
		if (Definition.Parts.Num() == 1)
		{
			const FNGBuildPart& Part = Definition.Parts[0];
			if (const UStaticMesh* Mesh = Part.ResolveMesh())
			{
				return NGBuildSnap::FHull::ForMesh(*Mesh).Transformed(Part.Transform * Transform);
			}
		}
		const FBox Bounds = Definition.GetBounds();
		const TArray<FVector> Corners{
			{Bounds.Min.X, Bounds.Min.Y, Bounds.Min.Z}, {Bounds.Max.X, Bounds.Min.Y, Bounds.Min.Z},
			{Bounds.Max.X, Bounds.Max.Y, Bounds.Min.Z}, {Bounds.Min.X, Bounds.Max.Y, Bounds.Min.Z},
			{Bounds.Min.X, Bounds.Min.Y, Bounds.Max.Z}, {Bounds.Max.X, Bounds.Min.Y, Bounds.Max.Z},
			{Bounds.Max.X, Bounds.Max.Y, Bounds.Max.Z}, {Bounds.Min.X, Bounds.Max.Y, Bounds.Max.Z}};
		return NGBuildSnap::FHull::FromPoints(Corners).Transformed(Transform);
	}

	struct FSnapCandidate
	{
		FTransform Transform;
		TWeakObjectPtr<ANGBuiltStructure> Target;
		FVector Point = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		double Score = 0.;
	};
}

bool FNGBuildPlacement::IsClear(const APawn& Pawn, const UNGBuildDefinition& Definition, const FTransform& Transform)
{
	FCollisionObjectQueryParams Objects;
	for (const ECollisionChannel Channel : {ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody})
		Objects.AddObjectTypesToQuery(Channel);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildOverlap), false);
	for (const FNGBuildPart& Part : Definition.Parts)
	{
		const auto* Mesh = Part.ResolveMesh();
		if (!Mesh) return false;
		const FTransform PartWorld = Part.Transform * Transform;
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Extent = Bounds.GetExtent() * PartWorld.GetScale3D().GetAbs();
		const FVector Margin = (Extent * 0.15).ComponentMin(FVector(2.5)).ComponentMax(FVector(SurfaceClearance));
		const FVector InsetExtent = (Extent - Margin).ComponentMax(FVector(0.1));
		if (Pawn.GetWorld()->OverlapAnyTestByObjectType(PartWorld.TransformPosition(Bounds.GetCenter()),
			PartWorld.GetRotation(), Objects, FCollisionShape::MakeBox(InsetExtent), Query)) return false;
	}
	return true;
}

bool FNGBuildPlacement::IsGrounded(UWorld& World, const UNGBuildDefinition& Definition, const FTransform& Transform)
{
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildGround), false);
	for (const FNGBuildPart& Part : Definition.Parts)
	{
		const auto* Mesh = Part.ResolveMesh();
		if (!Mesh) continue;
		const FTransform PartWorld = Part.Transform * Transform;
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Extent = Bounds.GetExtent() * PartWorld.GetScale3D().GetAbs() + FVector(SurfaceClearance + 2.0);
		TArray<FOverlapResult> Overlaps;
		if (World.OverlapMultiByObjectType(Overlaps, PartWorld.TransformPosition(Bounds.GetCenter()),
			PartWorld.GetRotation(), Objects, FCollisionShape::MakeBox(Extent), Query))
		{
			for (const FOverlapResult& Overlap : Overlaps)
			{
				if (!Cast<ANGBuiltStructure>(Overlap.GetActor()))
				{
					return true;
				}
			}
		}
	}
	return false;
}

void FNGBuildPlacement::GetNeighbors(const ANGBuiltStructure& Anchor, TArray<FTransform>& OutNeighbors)
{
	OutNeighbors.Reset();
	const UNGBuildDefinition* Def = Anchor.GetDefinition();
	if (!Def || !Def->IsUsable()) return;

	const FTransform BaseTransform = Anchor.GetActorTransform();
	const NGBuildSnap::FHull Hull = BuildDefinitionHull(*Def, BaseTransform);
	TArray<NGBuildSnap::FCandidate> Pairs;
	NGBuildSnap::GetPairs(Hull, Hull, nullptr, Pairs);
	for (const NGBuildSnap::FCandidate& Pair : Pairs)
	{
		FTransform Next = BaseTransform;
		Next.AddToTranslation(Pair.Offset);
		OutNeighbors.Add(Next);
	}
}

bool FNGBuildPlacement::TraceView(const APawn& Pawn, FHitResult& Hit, const FNGBuildView* View)
{
	FVector Start = FVector::ZeroVector;
	FVector Dir = FVector::ForwardVector;
	if (View)
	{
		Start = View->Origin;
		Dir = View->Direction.GetSafeNormal();
	}
	else
	{
		const AController* Controller = Pawn.GetController();
		if (!Controller) return false;
		FRotator Rot;
		Controller->GetPlayerViewPoint(Start, Rot);
		Dir = Rot.Vector();
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildTarget), true, &Pawn);
	TArray<AActor*> Attached;
	Pawn.GetAttachedActors(Attached, true, true);
	Query.AddIgnoredActors(Attached);
	if (!Pawn.GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Dir * (BuildReach + 500.),
		ECC_Visibility, Query) || FVector::DistSquared(Hit.ImpactPoint, Pawn.GetActorLocation()) > FMath::Square(BuildReach))
		return false;

	if (!Pawn.HasAuthority()) return true;
	FHitResult Occlusion;
	const FVector Eyes = Pawn.GetPawnViewLocation();
	return !Pawn.GetWorld()->LineTraceSingleByChannel(Occlusion, Eyes, Hit.ImpactPoint, ECC_Visibility, Query)
		|| (Occlusion.GetComponent() == Hit.GetComponent() && FVector::DistSquared(Occlusion.ImpactPoint, Hit.ImpactPoint) <= 100.);
}

FNGBuildPlacement FNGBuildPlacement::Find(const APawn& Pawn, const UNGBuildDefinition& Definition, uint8 RotationTicks,
	int32 Candidate, const FNGBuildView* View, uint8 Depth)
{
	FNGBuildPlacement Result;
	FHitResult Hit;
	if (!Definition.IsUsable() || !TraceView(Pawn, Hit, View)) return Result;
	Result.AimPoint = Hit.ImpactPoint;
	UPrimitiveComponent* Surface = Hit.GetComponent();
	auto* Structure = Cast<ANGBuiltStructure>(Hit.GetActor());
	if (!Surface) return Result;
	const ECollisionChannel SurfaceType = Surface->GetCollisionObjectType();
	const bool bWorldSupport = SurfaceType == ECC_WorldStatic
		|| (SurfaceType == ECC_WorldDynamic && Surface->GetComponentVelocity().IsNearlyZero());
	if (!Structure && (!bWorldSupport || Surface->IsSimulatingPhysics(Hit.BoneName))) return Result;

	const auto* Character = Cast<ACharacter>(&Pawn);
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const FVector Up = Movement ? -Movement->GetGravityDirection() : Pawn.GetActorUpVector();
	const FBox Bounds = Definition.GetBounds();
	if (!Bounds.IsValid) return Result;

	const double DepthOffset = -(static_cast<double>(Depth) * 0.1) * Bounds.GetSize().Z;

	const bool bSnapEnabled = Candidate != MIN_int32;
	if (bSnapEnabled)
	{
		TArray<ANGBuiltStructure*> SnapTargets;
		if (Structure)
		{
			SnapTargets.Add(Structure);
		}
		else
		{
			TArray<FOverlapResult> Nearby;
			Pawn.GetWorld()->OverlapMultiByObjectType(Nearby, Hit.ImpactPoint, FQuat::Identity,
				FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(EdgeSnapRange));
			for (const FOverlapResult& Overlap : Nearby)
			{
				if (auto* Neighbor = Cast<ANGBuiltStructure>(Overlap.GetActor()))
				{
					SnapTargets.AddUnique(Neighbor);
				}
			}
		}

		FVector ViewDir = FVector::ForwardVector;
		if (View)
		{
			ViewDir = View->Direction.GetSafeNormal();
		}
		else if (const AController* PC = Pawn.GetController())
		{
			FVector Dummy;
			FRotator Rot;
			PC->GetPlayerViewPoint(Dummy, Rot);
			ViewDir = Rot.Vector();
		}

		TArray<FSnapCandidate> Candidates;
		for (ANGBuiltStructure* TargetStruct : SnapTargets)
		{
			const UNGBuildDefinition* TargetDef = TargetStruct ? TargetStruct->GetDefinition() : nullptr;
			if (!TargetDef || !TargetDef->IsUsable()) continue;
			const FQuat Rotation = GetBuildRotation(Up, TargetStruct, RotationTicks);
			const FVector BaseOrigin = Hit.ImpactPoint + Hit.ImpactNormal * (GetSupportDistance(Bounds, Rotation, Hit.ImpactNormal) + SurfaceClearance)
				- Rotation.RotateVector(Bounds.GetCenter());
			const FTransform BaseTransform(Rotation, BaseOrigin);
			const NGBuildSnap::FHull FixedHull = BuildDefinitionHull(*TargetDef, TargetStruct->GetActorTransform());
			const NGBuildSnap::FHull MovingHull = BuildDefinitionHull(Definition, BaseTransform);
			const NGBuildSnap::FAim Aim{Hit.ImpactPoint, Hit.ImpactNormal, ViewDir, Up, TargetStruct == Structure};

			TArray<NGBuildSnap::FCandidate> Pairs;
			NGBuildSnap::GetPairs(FixedHull, MovingHull, &Aim, Pairs);
			for (const NGBuildSnap::FCandidate& Pair : Pairs)
			{
				FTransform FinalTransform = BaseTransform;
				FinalTransform.AddToTranslation(Pair.Offset);
				Candidates.Add({FinalTransform, TargetStruct, Pair.Point, Pair.Normal, Pair.Score});
			}
		}

		Candidates.StableSort([](const FSnapCandidate& A, const FSnapCandidate& B) { return A.Score < B.Score; });

		TArray<FSnapCandidate> UniqueCandidates;
		UniqueCandidates.Reserve(FMath::Min(Candidates.Num(), 32));
		for (const FSnapCandidate& Entry : Candidates)
		{
			const bool bDuplicate = UniqueCandidates.ContainsByPredicate([&Entry](const FSnapCandidate& Existing)
			{
				return Existing.Transform.GetLocation().Equals(Entry.Transform.GetLocation(), 1.0)
					&& Existing.Transform.GetRotation().Equals(Entry.Transform.GetRotation(), 0.01);
			});
			if (!bDuplicate)
			{
				UniqueCandidates.Add(Entry);
				if (UniqueCandidates.Num() >= 32) break;
			}
		}

		TArray<FSnapCandidate> SupportedCandidates;
		TArray<FSnapCandidate> ClearCandidates;
		for (const FSnapCandidate& Entry : UniqueCandidates)
		{
			if (!IsClear(Pawn, Definition, Entry.Transform)) continue;
			if (ANGBuiltStructure::PredictSupport(Definition, Entry.Transform, Entry.Target.Get()) > 0.f)
			{
				SupportedCandidates.Add(Entry);
				if (SupportedCandidates.Num() >= 16) break;
			}
			else if (ClearCandidates.Num() < 16)
			{
				ClearCandidates.Add(Entry);
			}
		}

		const TArray<FSnapCandidate>& ValidCandidates = !SupportedCandidates.IsEmpty() ? SupportedCandidates : ClearCandidates;
		const TArray<FSnapCandidate>& Pool = !ValidCandidates.IsEmpty() ? ValidCandidates : UniqueCandidates;
		if (!Pool.IsEmpty())
		{
			const int32 PoolCount = FMath::Min(Pool.Num(), 16);
			int32 Index = FMath::Clamp(Candidate, 0, PoolCount - 1);
			if (View && View->LockedAnchor && View->LockedAnchor->Holds(Result.AimPoint))
			{
				const int32 Match = View->LockedAnchor->FindMatch(Pool, PoolCount);
				if (Match == INDEX_NONE)
				{
					Result.CandidateCount = PoolCount;
					return Result;
				}
				Index = Match;
			}
			Result.CandidateIndex = Index;
			const FSnapCandidate& Picked = Pool[Index];
			Result.Transform = Picked.Transform;
			Result.Target = Picked.Target;
			Result.SnapPoint = Picked.Point;
			Result.SnapNormal = Picked.Normal;
			Result.CandidateCount = PoolCount;
			Result.bHasTarget = true;
			Result.bSnapped = true;
			Result.bCanPlace = !ValidCandidates.IsEmpty();
			return Result;
		}
	}

	const FQuat Rotation = GetBuildRotation(Up, nullptr, RotationTicks);
	const FVector Normal = Hit.ImpactNormal;
	FVector Center = Hit.ImpactPoint + Normal * (GetSupportDistance(Bounds, Rotation, Normal) + SurfaceClearance + DepthOffset);
	const bool bLargeSet = !Structure && Definition.Parts.Num() > 1
		&& Bounds.GetExtent().GetMax() > BuildReach * .75;
	if (bLargeSet && (Normal | Up) > .85)
	{
		const FVector Away = FVector::VectorPlaneProject(Hit.ImpactPoint - Pawn.GetActorLocation(), Normal).GetSafeNormal();
		Center += Away * GetSupportDistance(Bounds, Rotation, Away);
	}
	Result.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.GetCenter()));
	if (bLargeSet)
	{
		if ((Normal | Up) < .5) return Result;
		Result.Transform.AddToTranslation(-Normal * DepthOffset);
		if (!NGBuildSurface::Settle(*Surface, Definition, Result.Transform, BuildReach, SurfaceClearance)) return Result;
		Result.Transform.AddToTranslation(Up * DepthOffset);
	}
	Result.Target = Structure;
	Result.SnapPoint = Hit.ImpactPoint;
	Result.SnapNormal = Normal;
	Result.bHasTarget = true;
	Result.bCanPlace = IsClear(Pawn, Definition, Result.Transform);
	return Result;
}
