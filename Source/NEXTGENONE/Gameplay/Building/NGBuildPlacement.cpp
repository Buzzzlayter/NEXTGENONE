#include "Gameplay/Building/NGBuildPlacement.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuiltStructure.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"

namespace
{
	constexpr double BuildReach = 900.;
	constexpr double SurfaceClearance = 0.75;

	FVector GetWorldExtent(const FBox& Bounds, const FQuat& Rotation, const FVector& Normal)
	{
		return Bounds.GetExtent() * Rotation.UnrotateVector(Normal).GetAbs();
	}

	double GetSupportDistance(const FBox& Bounds, const FQuat& Rotation, const FVector& Normal)
	{
		const FVector Projected = GetWorldExtent(Bounds, Rotation, Normal);
		return Projected.X + Projected.Y + Projected.Z;
	}

	FQuat GetBuildRotation(const FVector& GravityUp, const ANGBuiltStructure* SnapTarget, uint8 QuarterTurns)
	{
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
		return Base * FQuat(FVector::UpVector, QuarterTurns * UE_DOUBLE_HALF_PI);
	}

	bool IsClear(const APawn& Pawn, const UNGBuildDefinition& Definition, const FTransform& Transform)
	{
		FCollisionObjectQueryParams Objects;
		for (const ECollisionChannel Channel : {ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody})
			Objects.AddObjectTypesToQuery(Channel);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildOverlap), false);
		for (const FNGBuildPart& Part : Definition.Parts)
		{
			const FTransform PartWorld = Part.Transform * Transform;
			const FBox Bounds = Part.Mesh->GetBoundingBox();
			const FVector Extent = Bounds.GetExtent() * PartWorld.GetScale3D().GetAbs();
			const FVector InsetExtent = (Extent - FVector(SurfaceClearance)).ComponentMax(FVector(0.1));
			if (Pawn.GetWorld()->OverlapAnyTestByObjectType(PartWorld.TransformPosition(Bounds.GetCenter()),
				PartWorld.GetRotation(), Objects, FCollisionShape::MakeBox(InsetExtent), Query)) return false;
		}
		return true;
	}

	FVector SnapToFace(const FBox& MovingBounds, const FQuat& Rotation, const FHitResult& Hit,
		const UStaticMeshComponent& FixedMesh, FVector& Normal)
	{
		const FTransform FixedTransform = FixedMesh.GetComponentTransform();
		const FBox Bounds = FixedMesh.GetStaticMesh()->GetBoundingBox();
		const FVector LocalNormal = FixedTransform.InverseTransformVectorNoScale(Normal);
		int32 FaceAxis = 0;
		for (int32 Axis = 1; Axis < 3; ++Axis)
			if (FMath::Abs(LocalNormal[Axis]) > FMath::Abs(LocalNormal[FaceAxis])) FaceAxis = Axis;
		FVector FaceNormal = FVector::ZeroVector;
		FaceNormal[FaceAxis] = FMath::Sign(LocalNormal[FaceAxis]);
		Normal = FixedTransform.TransformVectorNoScale(FaceNormal);

		const FVector LocalHit = FixedTransform.InverseTransformPosition(Hit.ImpactPoint);
		const FVector Extent = Bounds.GetExtent();
		FVector FacePoint = Bounds.GetCenter() + Extent * FaceNormal;
		FVector MovingOffset = FVector::ZeroVector;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (Axis == FaceAxis) continue;
			const double RelativeHit = LocalHit[Axis] - FacePoint[Axis];
			if (FMath::Abs(RelativeHit) < Extent[Axis] * .7) continue;
			const double Side = FMath::Sign(RelativeHit);
			FacePoint[Axis] += Side * Extent[Axis];
			FVector LocalAxis = FVector::ZeroVector;
			LocalAxis[Axis] = Side;
			const FVector WorldAxis = FixedTransform.TransformVectorNoScale(LocalAxis);
			MovingOffset -= WorldAxis * GetSupportDistance(MovingBounds, Rotation, WorldAxis);
		}
		return FixedTransform.TransformPosition(FacePoint) + MovingOffset;
	}
}

bool FNGBuildPlacement::TraceView(const APawn& Pawn, FHitResult& Hit)
{
	const AController* Controller = Pawn.GetController();
	if (!Controller) return false;
	FVector Start;
	FRotator View;
	Controller->GetPlayerViewPoint(Start, View);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildTarget), true, &Pawn);
	TArray<AActor*> Attached;
	Pawn.GetAttachedActors(Attached, true, true);
	Query.AddIgnoredActors(Attached);
	if (!Pawn.GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + View.Vector() * (BuildReach + 500.),
		ECC_Visibility, Query) || FVector::DistSquared(Hit.ImpactPoint, Pawn.GetActorLocation()) > FMath::Square(BuildReach))
		return false;

	if (!Pawn.HasAuthority()) return true;
	FHitResult Occlusion;
	const FVector Eyes = Pawn.GetPawnViewLocation();
	return !Pawn.GetWorld()->LineTraceSingleByChannel(Occlusion, Eyes, Hit.ImpactPoint, ECC_Visibility, Query)
		|| (Occlusion.GetComponent() == Hit.GetComponent() && FVector::DistSquared(Occlusion.ImpactPoint, Hit.ImpactPoint) <= 100.);
}

FNGBuildPlacement FNGBuildPlacement::Find(const APawn& Pawn, const UNGBuildDefinition& Definition, uint8 QuarterTurns)
{
	FNGBuildPlacement Result;
	FHitResult Hit;
	if (!Definition.IsUsable() || !TraceView(Pawn, Hit)) return Result;
	const UPrimitiveComponent* Surface = Hit.GetComponent();
	const auto* Structure = Cast<ANGBuiltStructure>(Hit.GetActor());
	if (!Surface) return Result;
	const ECollisionChannel SurfaceType = Surface->GetCollisionObjectType();
	const bool bWorldSupport = SurfaceType == ECC_WorldStatic
		|| (SurfaceType == ECC_WorldDynamic && Surface->GetComponentVelocity().IsNearlyZero());
	if (!Structure && (!bWorldSupport || Surface->IsSimulatingPhysics(Hit.BoneName))) return Result;

	const auto* Character = Cast<ACharacter>(&Pawn);
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const FVector Up = Movement ? -Movement->GetGravityDirection() : Pawn.GetActorUpVector();
	const auto* FixedMesh = Cast<UStaticMeshComponent>(Surface);
	const bool bSnap = Structure && FixedMesh && FixedMesh->GetStaticMesh();
	const FQuat Rotation = GetBuildRotation(Up, bSnap ? Structure : nullptr, QuarterTurns);
	const FBox Bounds = Definition.GetBounds();
	FVector Normal = Hit.ImpactNormal;
	FVector Contact = Hit.ImpactPoint;
	if (bSnap) Contact = SnapToFace(Bounds, Rotation, Hit, *FixedMesh, Normal);

	const FVector Center = Contact + Normal * (GetSupportDistance(Bounds, Rotation, Normal) + SurfaceClearance);
	Result.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.GetCenter()));
	Result.bHasTarget = true;
	Result.bCanPlace = IsClear(Pawn, Definition, Result.Transform);
	return Result;
}
