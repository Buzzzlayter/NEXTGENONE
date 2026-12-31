#include "Gameplay/Building/NGBuildPlacement.h"
#include "Gameplay/Building/NGBuildDefinition.h"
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
	constexpr double EdgeSnapRange = 55.;

	double GetSupportDistance(const FBox& Bounds, const FQuat& Rotation, const FVector& Normal)
	{
		return FVector::DotProduct(Bounds.GetExtent(), Rotation.UnrotateVector(Normal).GetAbs());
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
			const auto* Mesh = Part.ResolveMesh();
			if (!Mesh) return false;
			const FTransform PartWorld = Part.Transform * Transform;
			const FBox Bounds = Mesh->GetBoundingBox();
			const FVector Extent = Bounds.GetExtent() * PartWorld.GetScale3D().GetAbs();
			const FVector InsetExtent = (Extent - FVector(SurfaceClearance)).ComponentMax(FVector(0.1));
			if (Pawn.GetWorld()->OverlapAnyTestByObjectType(PartWorld.TransformPosition(Bounds.GetCenter()),
				PartWorld.GetRotation(), Objects, FCollisionShape::MakeBox(InsetExtent), Query)) return false;
		}
		return true;
	}

	struct FSnapFace
	{
		FTransform Transform;
		double Score;
	};

	void AddSnapFaces(const UStaticMeshComponent& Mesh, const ANGBuiltStructure& Structure, const FHitResult& Hit,
		const FBox& MovingBounds, const FVector& Up, uint8 QuarterTurns, TArray<FSnapFace>& Faces)
	{
		const UStaticMesh* StaticMesh = Mesh.GetStaticMesh();
		if (!StaticMesh) return;
		const FTransform Frame = Structure.GetActorTransform();
		const FBox Target = StaticMesh->GetBoundingBox().TransformBy(Mesh.GetComponentTransform().GetRelativeTransform(Frame));
		const FQuat Rotation = GetBuildRotation(Up, &Structure, QuarterTurns);
		const FQuat RelativeRotation = Frame.GetRotation().Inverse() * Rotation;
		const FVector Point = Frame.InverseTransformPosition(Hit.ImpactPoint);
		const FVector LocalNormal = Frame.InverseTransformVectorNoScale(Hit.ImpactNormal);
		const FVector Normal = LocalNormal.GetAbs();
		const bool bDirectHit = Hit.GetComponent() == &Mesh;
		const int32 HitAxis = Normal.X >= Normal.Y && Normal.X >= Normal.Z ? 0 : (Normal.Y >= Normal.Z ? 1 : 2);
		const FVector TargetCenter = Target.GetCenter();

		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (!bDirectHit && Axis == 2) continue;
			const bool bHitFace = bDirectHit && Axis == HitAxis;
			const double Side = (bHitFace ? LocalNormal[Axis] : Point[Axis] - TargetCenter[Axis]) >= 0. ? 1. : -1.;
			const double Edge = Side > 0. ? Target.Max[Axis] : Target.Min[Axis];
			const double Distance = FMath::Abs(Point[Axis] - Edge);
			const double Range = bDirectHit ? FMath::Min(EdgeSnapRange, Target.GetExtent()[Axis] * .45) : EdgeSnapRange;
			if (!bHitFace && Distance > Range) continue;
			if (!bDirectHit && (Side * (Point[Axis] - Edge) < -SurfaceClearance
				|| FVector::DistSquared(Point, Target.GetClosestPointTo(Point)) > FMath::Square(EdgeSnapRange))) continue;

			FVector FaceNormal = FVector::ZeroVector;
			FaceNormal[Axis] = Side;
			FVector Center = TargetCenter;
			Center[Axis] = Edge + Side * (GetSupportDistance(MovingBounds, RelativeRotation, FaceNormal) + SurfaceClearance);
			if (Axis != 2)
			{
				const double MovingHeight = GetSupportDistance(MovingBounds, RelativeRotation, FVector::UpVector);
				const bool bAlignTop = bDirectHit && Point.Z > TargetCenter.Z;
				Center.Z = bAlignTop ? Target.Max.Z - MovingHeight : Target.Min.Z + MovingHeight;
			}
			const FTransform Transform(Rotation, Frame.TransformPosition(Center) - Rotation.RotateVector(MovingBounds.GetCenter()));
			const double BeyondCorner = !bDirectHit ? FMath::Abs(Point[1 - Axis] - Target.GetClosestPointTo(Point)[1 - Axis]) : 0.;
			Faces.Add({Transform, bHitFace ? EdgeSnapRange + 1. : Distance + 2. * BeyondCorner});
		}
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
	const FBox Bounds = Definition.GetBounds();
	if (!Bounds.IsValid) return Result;
	TArray<FSnapFace> Faces;
	if (Structure && FixedMesh)
	{
		AddSnapFaces(*FixedMesh, *Structure, Hit, Bounds, Up, QuarterTurns, Faces);
	}
	else
	{
		TArray<FOverlapResult> Nearby;
		Pawn.GetWorld()->OverlapMultiByObjectType(Nearby, Hit.ImpactPoint, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(EdgeSnapRange));
		TSet<const UStaticMeshComponent*> Checked;
		for (const FOverlapResult& Overlap : Nearby)
		{
			const auto* Neighbor = Cast<ANGBuiltStructure>(Overlap.GetActor());
			const auto* Mesh = Cast<UStaticMeshComponent>(Overlap.GetComponent());
			if (!Neighbor || !Mesh || Checked.Contains(Mesh)) continue;
			Checked.Add(Mesh);
			AddSnapFaces(*Mesh, *Neighbor, Hit, Bounds, Up, QuarterTurns, Faces);
		}
	}
	Faces.StableSort([](const FSnapFace& A, const FSnapFace& B) { return A.Score < B.Score; });
	for (const FSnapFace& Face : Faces)
		if (IsClear(Pawn, Definition, Face.Transform)) return {Face.Transform, true, true};
	if (Structure && !Faces.IsEmpty()) return {Faces[0].Transform, true, false};

	const FQuat Rotation = GetBuildRotation(Up, nullptr, QuarterTurns);
	const FVector Normal = Hit.ImpactNormal;
	const FVector Center = Hit.ImpactPoint + Normal * (GetSupportDistance(Bounds, Rotation, Normal) + SurfaceClearance);
	Result.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.GetCenter()));
	Result.bHasTarget = true;
	Result.bCanPlace = IsClear(Pawn, Definition, Result.Transform);
	return Result;
}
