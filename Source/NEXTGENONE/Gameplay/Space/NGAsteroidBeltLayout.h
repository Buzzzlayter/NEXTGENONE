#pragma once

#include "CoreMinimal.h"

struct FNGAsteroidBelt;
struct FRandomStream;

class FNGAsteroidBeltLayout
{
public:
	FNGAsteroidBeltLayout(const FNGAsteroidBelt& Belt, int32 SystemSeed);
	FVector Sample(const FRandomStream& Random) const;

private:
	const FNGAsteroidBelt& Settings;
	FVector NoiseOffset = FVector::ZeroVector;
	double ArcPhase = 0.0;
	double ArcFrequency = 1.0;
	double VerticalWarp = 0.0;
	double InnerRadiusSquared = 0.0;
	double OuterRadiusSquared = 0.0;
};
