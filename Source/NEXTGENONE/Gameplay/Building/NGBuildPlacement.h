#pragma once

#include "CoreMinimal.h"
#include "Gameplay/Building/NGBuildSnapAnchor.h"

class ANGBuiltStructure;
class APawn;
class UNGBuildDefinition;

struct FNGBuildView
{
	FVector Origin = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	const FNGBuildSnapAnchor* LockedAnchor = nullptr;
	const FTransform* ExpectedSnap = nullptr;
};

struct FNGSupportLeg
{
	FVector TopWorld = FVector::ZeroVector;
	FVector BottomWorld = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	FVector2D Inset = FVector2D::ZeroVector;
	double Length = 0.;

	FTransform GetMeshTransform(const FBox& Box) const
	{
		const FVector Half = Box.GetExtent().ComponentMax(FVector(.01));
		const double WidthScale = FMath::Min3(1., .95 * Inset.X / Half.X, .95 * Inset.Y / Half.Y);
		const FVector Scale(WidthScale, WidthScale, (Length + 6.) / (2. * Half.Z));
		const FVector Top(Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z);
		return FTransform(Rotation, TopWorld - Rotation.RotateVector(Top * Scale), Scale);
	}
};

struct FNGBuildPlacement
{
	FTransform Transform;
	TWeakObjectPtr<ANGBuiltStructure> Target;
	FVector AimPoint = FVector::ZeroVector;
	FVector SnapPoint = FVector::ZeroVector;
	FVector SnapNormal = FVector::UpVector;
	int32 CandidateIndex = 0;
	int32 CandidateCount = 0;
	bool bHasTarget = false;
	bool bSnapped = false;
	bool bCanPlace = false;

	FTransform PreviewPose(const FTransform& Current, bool bInitialized, float Speed, float DeltaTime) const
	{
		if (!bInitialized || Speed <= 0.f
			|| FVector::DistSquared(Current.GetLocation(), Transform.GetLocation()) > FMath::Square(600.))
			return Transform;
		if (DeltaTime <= 0.f) return Current;
		const float Alpha = 1.f - FMath::Exp(-Speed * DeltaTime);
		return FTransform(
			FQuat::Slerp(Current.GetRotation(), Transform.GetRotation(), Alpha).GetNormalized(),
			FMath::Lerp(Current.GetLocation(), Transform.GetLocation(), Alpha),
			FMath::Lerp(Current.GetScale3D(), Transform.GetScale3D(), Alpha));
	}

	static double GetReachForDefinition(const UNGBuildDefinition* Definition);
	static bool TraceView(const APawn& Pawn, FHitResult& Hit, const FNGBuildView* View = nullptr, double MaxReach = 900.);
	static bool IsClear(const APawn& Pawn, const UNGBuildDefinition& Definition, const FTransform& Transform,
		const AActor* IgnoreActor = nullptr);
	static bool IsGrounded(UWorld& World, const UNGBuildDefinition& Definition, const FTransform& Transform);
	static int32 ComputeSupportLegs(const UWorld& World, const UNGBuildDefinition& Definition, const FTransform& Transform,
		const AActor* IgnoreActor, TArray<FNGSupportLeg>& OutLegs);
	static void GetNeighbors(const ANGBuiltStructure& Anchor, TArray<FTransform>& OutNeighbors);
	static NEXTGENONE_API FNGBuildPlacement Find(const APawn& Pawn, const UNGBuildDefinition& Definition, uint8 RotationTicks,
		int32 Candidate = 0, const FNGBuildView* View = nullptr, uint8 Depth = 5,
		const FTransform* PreferredTransform = nullptr, bool bDrawDebug = false);
};
