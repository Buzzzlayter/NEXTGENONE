#include "Gameplay/Space/NGAsteroidBeltLayout.h"

#include "Gameplay/Space/NGSolarSystemDefinition.h"
#include "Math/RandomStream.h"

FNGAsteroidBeltLayout::FNGAsteroidBeltLayout(const FNGAsteroidBelt& Belt, int32 SystemSeed)
	: Settings(Belt)
{
	FRandomStream Random(static_cast<int32>(HashCombine(GetTypeHash(SystemSeed), 0xBE17u)));
	const double OffsetX = Random.FRandRange(-128.0, 128.0);
	const double OffsetY = Random.FRandRange(-128.0, 128.0);
	const double OffsetZ = Random.FRandRange(-128.0, 128.0);
	NoiseOffset = FVector(OffsetX, OffsetY, OffsetZ);
	InnerRadiusSquared = FMath::Square(FMath::Max(0.0, Belt.Radius - Belt.HalfWidth));
	OuterRadiusSquared = FMath::Square(FMath::Max(0.0, Belt.Radius + Belt.HalfWidth));
}

FVector FNGAsteroidBeltLayout::Sample(const FRandomStream& Random) const
{
	const double DensityFrequency = FMath::Clamp(Settings.ClusterCount, 1, 24) / UE_DOUBLE_PI;
	const double DensityContrast = FMath::Clamp(Settings.ClusterProbability, 0.f, 1.f);
	const int32 GapCount = FMath::Max(0, Settings.GapCount);
	const double GapSpacing = 1.0 / (GapCount + 1.0);
	const double HalfGapWidth = FMath::Clamp(Settings.GapWidthRatio, 0.f, 0.3f) * 0.5;

	FVector Position = FVector::ZeroVector;
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const double RadiusT = Random.FRand();
		const double Angle = Random.FRandRange(0.0, 2.0 * UE_DOUBLE_PI);
		const double HeightT = Random.FRandRange(-1.0, 1.0);
		const double Radius = FMath::Sqrt(FMath::Lerp(InnerRadiusSquared, OuterRadiusSquared, RadiusT));
		const double RadiusInField = FMath::Lerp(0.78, 1.36, RadiusT);
		const FVector Domain = FVector(FMath::Cos(Angle) * RadiusInField, FMath::Sin(Angle) * RadiusInField, HeightT * 0.8) * DensityFrequency;

		const double Coarse = FMath::PerlinNoise3D(Domain + NoiseOffset);
		const double Medium = FMath::PerlinNoise3D(Domain * 2.07 + NoiseOffset + FVector(23.0, 7.0, 41.0));
		const double Fine = FMath::PerlinNoise3D(Domain * 4.31 + NoiseOffset + FVector(11.0, 59.0, 19.0));
		const double Fractal = Coarse * 0.48 + Medium * 0.33 + Fine * 0.19;
		const double Density = FMath::SmoothStep(-0.28, 0.34, Fractal);
		const double HeightFalloff = 1.0 - 0.35 * FMath::SmoothStep(0.55, 1.0, FMath::Abs(HeightT));
		double Acceptance = FMath::Lerp(1.0, FMath::Lerp(0.36, 1.0, Density), DensityContrast) * HeightFalloff;

		if (GapCount > 0 && HalfGapWidth > 0.0)
		{
			const double WarpedRadiusT = RadiusT - Coarse * FMath::Min(0.15, GapSpacing * 0.38);
			const double GapCenter = FMath::Clamp(FMath::RoundToDouble(WarpedRadiusT / GapSpacing), 1.0, static_cast<double>(GapCount)) * GapSpacing;
			const double GapEdge = FMath::SmoothStep(HalfGapWidth * 0.2, HalfGapWidth, FMath::Abs(WarpedRadiusT - GapCenter));
			Acceptance *= FMath::Lerp(0.65, 1.0, GapEdge);
		}

		const double TwistedAngle = Angle + (RadiusT - 0.5) * Settings.SpiralTwist;
		Position = FVector(Radius * FMath::Cos(TwistedAngle), Radius * FMath::Sin(TwistedAngle), HeightT * Settings.HalfThickness);
		if (Random.FRand() <= Acceptance)
		{
			break;
		}
	}
	return Position;
}
