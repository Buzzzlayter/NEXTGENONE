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
};

struct FNGBuildPlacement
{
	FTransform Transform;
	TWeakObjectPtr<ANGBuiltStructure> Target;
	FVector AimPoint = FVector::ZeroVector;
	FVector SnapPoint = FVector::ZeroVector;
	FVector SnapNormal = FVector::UpVector;
	int32 CandidateCount = 0;
	int32 CandidateIndex = 0;
	bool bHasTarget = false;
	bool bSnapped = false;
	bool bCanPlace = false;

	static bool TraceView(const APawn& Pawn, FHitResult& Hit, const FNGBuildView* View = nullptr);
	static bool IsClear(const APawn& Pawn, const UNGBuildDefinition& Definition, const FTransform& Transform);
	static bool IsGrounded(UWorld& World, const UNGBuildDefinition& Definition, const FTransform& Transform);
	static void GetNeighbors(const ANGBuiltStructure& Anchor, TArray<FTransform>& OutNeighbors);
	static FNGBuildPlacement Find(const APawn& Pawn, const UNGBuildDefinition& Definition, uint8 RotationTicks,
		int32 Candidate = 0, const FNGBuildView* View = nullptr, uint8 Depth = 0);
};
