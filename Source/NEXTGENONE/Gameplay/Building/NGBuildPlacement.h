#pragma once

#include "CoreMinimal.h"

class ANGBuiltStructure;
class APawn;
class UNGBuildDefinition;

struct FNGBuildPlacement
{
	FTransform Transform;
	bool bHasTarget = false;
	bool bCanPlace = false;

	static bool TraceView(const APawn& Pawn, FHitResult& Hit);
	static FNGBuildPlacement Find(const APawn& Pawn, const UNGBuildDefinition& Definition, uint8 QuarterTurns);
};
