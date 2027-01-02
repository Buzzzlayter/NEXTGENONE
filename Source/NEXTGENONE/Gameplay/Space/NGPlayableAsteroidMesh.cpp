#include "Gameplay/Space/NGPlayableAsteroidMesh.h"

#include "Math/RandomStream.h"

namespace
{
	const FVector RouteForward = FVector(-0.35837, 0.93358, 0.0).GetSafeNormal();
	const FVector RouteRight(RouteForward.Y, -RouteForward.X, 0.0);

	struct FAsteroidCrater
	{
		FVector Direction;
		double RadiusSquared;
		double Depth;
		double FlatFloor;
		double CentralPeak;
		double Erosion;
	};

	struct FCubeFace
	{
		FVector Normal;
		FVector U;
		FVector V;
	};

	const FCubeFace Faces[6] = {
		{FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1)},
		{FVector(-1, 0, 0), FVector(0, -1, 0), FVector(0, 0, 1)},
		{FVector(0, 1, 0), FVector(-1, 0, 0), FVector(0, 0, 1)},
		{FVector(0, -1, 0), FVector(1, 0, 0), FVector(0, 0, 1)},
		{FVector(0, 0, 1), FVector(0, 1, 0), FVector(-1, 0, 0)},
		{FVector(0, 0, -1), FVector(0, 1, 0), FVector(1, 0, 0)}
	};

	double Hash13(const FVector& P)
	{
		FVector Q(FMath::Frac(P.X * 0.1031), FMath::Frac(P.Y * 0.1031), FMath::Frac(P.Z * 0.1031));
		const double DotVal = Q.X * (Q.Z + 31.32) + Q.Y * (Q.Y + 31.32) + Q.Z * (Q.X + 31.32);
		Q += FVector(DotVal);
		return FMath::Frac((Q.X + Q.Y) * Q.Z);
	}

	FVector Hash33(const FVector& P)
	{
		FVector Q(FMath::Frac(P.X * 0.1031), FMath::Frac(P.Y * 0.1030), FMath::Frac(P.Z * 0.0973));
		const double DotVal = Q.X * (Q.Y + 33.33) + Q.Y * (Q.X + 33.33) + Q.Z * (Q.Z + 33.33);
		Q += FVector(DotVal);
		return FVector(
			FMath::Frac((Q.X + Q.Y) * Q.Z),
			FMath::Frac((Q.X + Q.Z) * Q.Y),
			FMath::Frac((Q.Y + Q.Z) * Q.X));
	}

	// Fast O(1) 8-tap cellular lunar crater field for overlapping mid/small craters
	double EvaluateCellularCraters(const FVector& Direction, const FVector& Offset, double Scale, double SpawnThreshold,
		double RimWarp, double& OutDust, double& OutRimRock)
	{
		const FVector SP = Direction * Scale + Offset * 0.13;
		const FVector BaseCell(FMath::FloorToDouble(SP.X), FMath::FloorToDouble(SP.Y), FMath::FloorToDouble(SP.Z));
		const FVector FracPos = SP - BaseCell;
		const FVector Shift(
			FMath::FloorToDouble(FracPos.X + 0.5),
			FMath::FloorToDouble(FracPos.Y + 0.5),
			FMath::FloorToDouble(FracPos.Z + 0.5));

		double HeightSum = 0.0;
		for (int32 Z = 0; Z <= 1; ++Z)
		{
			for (int32 Y = 0; Y <= 1; ++Y)
			{
				for (int32 X = 0; X <= 1; ++X)
				{
					const FVector Cell = BaseCell + Shift + FVector(X - 1.0, Y - 1.0, Z - 1.0);
					const double Spawn = Hash13(Cell + FVector(17.3, 9.1, 23.7));
					if (Spawn < SpawnThreshold)
					{
						continue;
					}
					const FVector Rnd = Hash33(Cell);
					const FVector Feature = Cell + FVector(0.18) + Rnd * 0.64;
					const double Dist = (SP - Feature).Size();
					const double NormT = (Spawn - SpawnThreshold) / FMath::Max(0.01, 1.0 - SpawnThreshold);
					const double Radius = FMath::Lerp(0.16, 0.44, FMath::Pow(NormT, 1.4)) * RimWarp;
					const double Q = Dist / FMath::Max(0.05, Radius);
					if (Q >= 1.48)
					{
						continue;
					}

					const double Age = FMath::Frac(Spawn * 19.37); // 0 = fresh sharp crater, 1 = old eroded depression
					const double Depth = FMath::Lerp(0.35, 1.0, FMath::Frac(Spawn * 31.7)) * FMath::Lerp(1.0, 0.48, Age);
					const double Bowl = FMath::Square(FMath::Clamp(1.0 - Q * Q, 0.0, 1.0));
					const double Flat = FMath::Min(Bowl, FMath::Lerp(0.62, 0.92, Age));
					const double RimSharpness = FMath::Lerp(4.2, 2.4, Age);
					const double RimArg = (Q - 1.02) * RimSharpness;
					const double Rim = FMath::Exp(-RimArg * RimArg) * FMath::Lerp(0.34, 0.14, Age);

					HeightSum += (Rim - Flat * 0.82) * Depth;
					OutDust = FMath::Max(OutDust, Flat * (0.45 + 0.45 * Age));
					OutRimRock = FMath::Max(OutRimRock, Rim * (1.25 - 0.6 * Age));
				}
			}
		}
		return FMath::Clamp(HeightSum, -1.0, 0.55);
	}

	double GetDisplacement(const FVector& Direction, const FVector& Offset, const TArray<FAsteroidCrater>& Craters,
		double& OutCraterDust, double& OutCraterRim)
	{
		// Domain warp breaks regular Perlin periodicity
		const FVector Warp(
			FMath::PerlinNoise3D(Direction * 2.4 + Offset * 0.51),
			FMath::PerlinNoise3D(Direction * 2.6 - Offset * 0.37 + FVector(13.7, 5.2, 9.4)),
			FMath::PerlinNoise3D(Direction * 2.3 + Offset * 0.63 + FVector(4.1, 19.8, 2.7)));
		const FVector WarpedDir = (Direction + Warp * 0.16).GetSafeNormal();

		const double Broad = FMath::PerlinNoise3D(WarpedDir * 2.8 + Offset);
		const double Mid = FMath::PerlinNoise3D(WarpedDir * 7.9 - Offset * 0.63);
		const double Fine = FMath::PerlinNoise3D(WarpedDir * 21.0 + Offset * 0.37);
		const double RimWarp = 1.0 + 0.13 * FMath::PerlinNoise3D(Direction * 13.5 + Offset * 0.29);

		double Height = Broad * 0.34 + Mid * 0.18 + Fine * 0.08;

		// Multi-scale overlapping cellular lunar craters
		Height += EvaluateCellularCraters(WarpedDir, Offset, 10.5, 0.44, RimWarp, OutCraterDust, OutCraterRim) * 0.36;
		Height += EvaluateCellularCraters(Direction, Offset * 1.37 + FVector(41.2, 17.8, 63.5), 24.0, 0.52, RimWarp, OutCraterDust, OutCraterRim) * 0.18;

		// Hero impact craters with varied lunar morphologies (bowl, flat-floored mare, central peak)
		for (const FAsteroidCrater& Crater : Craters)
		{
			const double DistanceSquared = 2.0 * (1.0 - FVector::DotProduct(Direction, Crater.Direction));
			if (DistanceSquared >= Crater.RadiusSquared * 1.55 * 1.55)
			{
				continue;
			}
			const double RawDist = FMath::Sqrt(FMath::Max(0.0, DistanceSquared / Crater.RadiusSquared));
			const double Distance = RawDist / RimWarp;
			if (Distance >= 1.48)
			{
				continue;
			}

			const double Bowl = 1.0 - FMath::SmoothStep(0.22, 0.96, Distance);
			const double ShapedBowl = FMath::Min(Bowl, Crater.FlatFloor);
			const double Peak = Crater.CentralPeak * FMath::Exp(-FMath::Square(Distance * 4.2));
			const double RimWidth = FMath::Lerp(0.28, 0.42, Crater.Erosion);
			const double Rim = FMath::SmoothStep(0.66, 0.98, Distance) * (1.0 - FMath::SmoothStep(0.98, 0.98 + RimWidth, Distance));
			const double RimAmp = FMath::Lerp(0.38, 0.18, Crater.Erosion);

			Height += Crater.Depth * (Rim * RimAmp + Peak * 0.32 - ShapedBowl * 0.78);
			OutCraterDust = FMath::Max(OutCraterDust, ShapedBowl * 0.85);
			OutCraterRim = FMath::Max(OutCraterRim, Rim * (1.1 - 0.5 * Crater.Erosion));
		}
		return FMath::Clamp(Height, -1.0, 1.0);
	}

	double GetLandscapeDisplacement(const FVector& Direction, const FVector& Offset, double& OutLowland, double& OutRidgeRock)
	{
		// Domain-warped lunar mare basins & hummocky highlands (replaces uniform 6-step terracing)
		const FVector Warp(
			FMath::PerlinNoise3D(Direction * 1.9 + Offset * 0.33),
			FMath::PerlinNoise3D(Direction * 2.1 - Offset * 0.47 + FVector(7.3, 19.1, 11.4)),
			FMath::PerlinNoise3D(Direction * 1.8 + Offset * 0.29 + FVector(23.5, 3.8, 15.2)));
		const FVector WarpedDir = (Direction + Warp * 0.22).GetSafeNormal();

		const double Continental = FMath::PerlinNoise3D(WarpedDir * 2.1 + Offset * 0.41);
		const double BasinNoise = FMath::PerlinNoise3D(WarpedDir * 5.2 - Offset * 0.57);
		const double RidgeNoise = FMath::PerlinNoise3D(WarpedDir * 8.4 + Offset * 0.83);
		const double WrinkleNoise = FMath::PerlinNoise3D(WarpedDir * 14.5 - Offset * 0.44);
		const double Fine = FMath::PerlinNoise3D(Direction * 26.0 - Offset * 0.29);

		// Smooth flat-bottomed lunar maria vs rugged highlands
		const double MareMask = FMath::SmoothStep(0.05, 0.62, -(Continental * 0.72 + BasinNoise * 0.28));
		const double Ridge = FMath::Pow(FMath::Max(0.0, 1.0 - FMath::Abs(RidgeNoise)), 1.8);
		const double Wrinkle = FMath::Pow(FMath::Max(0.0, 1.0 - FMath::Abs(WrinkleNoise)), 2.4) * (0.35 + 0.65 * MareMask);

		// Irregular highland hummocks (suppressed inside mare basins)
		const double HighlandHeight = (Continental * 0.55 + BasinNoise * 0.25 + (Ridge - 0.42) * 0.62) * (1.0 - MareMask * 0.78);
		const double MareFloor = -0.34 + BasinNoise * 0.08 + Wrinkle * 0.22;

		OutLowland = FMath::Clamp(MareMask * (1.0 - Wrinkle * 0.7), 0.0, 1.0);
		OutRidgeRock = FMath::Clamp((Ridge * (1.0 - MareMask * 0.6) + Wrinkle * 0.65) * 0.85, 0.0, 1.0);

		const double Height = FMath::Lerp(HighlandHeight, MareFloor, MareMask) + Fine * 0.07;
		return FMath::Clamp(Height, -1.0, 1.0);
	}

	FVector GetPosition(const FVector& Direction, const FVector& Radii, double ReliefScale, double TerrainBlend,
		double MeanRadius, const FVector& Offset, const TArray<FAsteroidCrater>& Craters,
		const TArray<FPlane>& Fractures, double& OutLowland, double& OutRockBoost)
	{
		double CraterDust = 0.0;
		double CraterRim = 0.0;
		double RidgeRock = 0.0;
		const double Legacy = GetDisplacement(Direction, Offset, Craters, CraterDust, CraterRim);
		const double Landscape = GetLandscapeDisplacement(Direction, Offset, OutLowland, RidgeRock);
		OutLowland = FMath::Clamp(FMath::Max(OutLowland, CraterDust * 0.85), 0.0, 1.0);
		OutRockBoost = FMath::Clamp(FMath::Max(CraterRim, RidgeRock * 0.75), 0.0, 1.0);

		const double SurfaceDistance = FMath::Acos(FMath::Clamp(Direction.Z, -1.0, 1.0)) * MeanRadius;
		const double NorthBlend = FMath::SmoothStep(8500.0, 12000.0, SurfaceDistance);
		const double Height = FMath::Lerp(Legacy, Landscape + Legacy * 0.45, TerrainBlend * NorthBlend);
		double RadiusFactor = 1.0 + FMath::Clamp(Height, -1.0, 1.0) * ReliefScale;
		if (NorthBlend > 0.0 && ReliefScale > 0.0)
		{
			const double Mass = FMath::PerlinNoise3D(Direction * 1.65 + Offset * 0.71);
			double BrokenRadius = 1.0 + ReliefScale * (Mass * 0.85 + Height * 0.85);
			for (const FPlane& Cut : Fractures)
			{
				const double Facing = FVector::DotProduct(Direction, Cut);
				if (Facing * BrokenRadius > Cut.W)
				{
					BrokenRadius = Cut.W / Facing;
				}
			}
			BrokenRadius += ReliefScale * Legacy * 0.22;
			RadiusFactor = FMath::Lerp(RadiusFactor, FMath::Clamp(BrokenRadius, 1.0 - ReliefScale, 1.0 + ReliefScale), NorthBlend);
		}
		return (Direction * Radii) * RadiusFactor;
	}
}

double FNGPlayableAsteroidMesh::GetBend(double Angle) const
{
	const double Fade = FMath::SmoothStep(0.25, 0.86, FMath::Abs(Angle));
	return Fade * (0.075 * FMath::Sin(4.0 * Angle + BendPhase) + 0.029 * FMath::Sin(7.0 * Angle - BendPhase));
}

FNGPlayableAsteroidMesh::FRouteSample FNGPlayableAsteroidMesh::SampleRoute(const FVector& Direction) const
{
	const double Angle = FMath::Atan2(Direction.Dot(RouteForward), Direction.Z);
	const double Latitude = FMath::Asin(FMath::Clamp(Direction.Dot(RouteRight), -1.0, 1.0));
	return {FMath::Abs(Latitude - GetBend(Angle)) * RouteRadius, FVector::Dist(Direction, PadUp) * RouteRadius};
}

FNGPlayableAsteroidRouteMetrics FNGPlayableAsteroidMesh::EvaluateRouteAtDirection(const FVector& Direction,
	const FVector& Radii, const FVector& ActorScale, int32 Seed, double RoadWidth, double BuildingPadRadius)
{
	FNGPlayableAsteroidRouteMetrics Out;
	const FVector SafeRadii = Radii.GetAbs().ComponentMax(FVector(1.0));
	const FVector ScaledRadii = SafeRadii * ActorScale.GetAbs().ComponentMax(FVector(UE_KINDA_SMALL_NUMBER));
	const double RouteRadius = (ScaledRadii.X + ScaledRadii.Y + ScaledRadii.Z) / 3.0;
	const double HalfWidth = ScaledRadii.GetMin() > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(RoadWidth * 0.5, 0.0, RouteRadius * 0.08) : 0.0;
	const double PadRadius = FMath::Clamp(BuildingPadRadius, 0.0, RouteRadius * 0.14);
	if (HalfWidth <= 0.0 && PadRadius <= 0.0) return Out;

	FRandomStream Random(Seed);
	const double BendPhase = Random.FRandRange(-256.f, 256.f);
	const auto EvalBend = [BendPhase](double Angle)
	{
		const double Fade = FMath::SmoothStep(0.25, 0.86, FMath::Abs(Angle));
		return Fade * (0.075 * FMath::Sin(4.0 * Angle + BendPhase) + 0.029 * FMath::Sin(7.0 * Angle - BendPhase));
	};

	constexpr double PadAngle = 0.70;
	const double PadBend = EvalBend(PadAngle);
	const FVector PadUp = (FVector::UpVector * FMath::Cos(PadAngle) + RouteForward * FMath::Sin(PadAngle)) * FMath::Cos(PadBend)
		+ RouteRight * FMath::Sin(PadBend);

	const FVector Up = (Direction.GetSafeNormal() * ScaledRadii).GetSafeNormal();
	const double Angle = FMath::Atan2(Up.Dot(RouteForward), Up.Z);
	const double Latitude = FMath::Asin(FMath::Clamp(Up.Dot(RouteRight), -1.0, 1.0));
	Out.RoadDistance = FMath::Abs(Latitude - EvalBend(Angle)) * RouteRadius;
	Out.PadDistance = FVector::Dist(Up, PadUp) * RouteRadius;
	Out.FromStart = RouteRadius * FMath::Acos(FMath::Clamp(Up.Z, -1.0, 1.0));
	Out.Grade = FMath::SmoothStep(600.0, 2000.0, Out.FromStart);
	Out.ArcLength = Angle * RouteRadius;

	if (HalfWidth > 0.0)
	{
		const double Shoulder = Out.RoadDistance - HalfWidth;
		Out.RoadMask = (1.0 - FMath::SmoothStep(-HalfWidth * 0.15, 160.0, Shoulder)) * Out.Grade;
		const double LateralT = Out.RoadDistance / HalfWidth;
		const double RutDelta = (LateralT - 0.42) / 0.17;
		Out.RutMask = FMath::Exp(-RutDelta * RutDelta) * Out.RoadMask;
		const double BermDelta = (Shoulder - 110.0) / 160.0;
		Out.BermMask = FMath::Exp(-BermDelta * BermDelta) * Out.Grade;
	}
	if (PadRadius > 0.0)
	{
		const double Edge = Out.PadDistance - PadRadius;
		Out.PadMask = 1.0 - FMath::SmoothStep(-PadRadius * 0.1, 350.0, Edge);
	}
	return Out;
}

bool FNGPlayableAsteroidMesh::IsClearOfRoute(const FVector& ScaledPosition, double Clearance) const
{
	if (HalfWidth <= 0.0) return true;
	const FRouteSample Sample = SampleRoute(ScaledPosition.GetSafeNormal());
	return Sample.RoadDistance > HalfWidth + 400.0 + Clearance
		&& (PadRadius <= 0.0 || Sample.PadDistance > PadRadius + 400.0 + Clearance);
}

void FNGPlayableAsteroidMesh::Generate(const FVector& Radii, int32 Resolution, int32 Seed, float Relief, int32 CraterCount, float TerrainBlend,
	const FVector& ActorScale, double RoadWidth, double BuildingPadRadius)
{
	Vertices.Reset();
	Normals.Reset();
	Triangles.Reset();
	UVs.Reset();
	Tangents.Reset();
	Colors.Reset();

	const FVector SafeRadii = Radii.GetAbs().ComponentMax(FVector(1.0));
	const int32 FaceResolution = FMath::Clamp(Resolution, 8, 1024);
	const int32 Side = FaceResolution + 1;
	const int32 VerticesPerFace = Side * Side;
	const double ReliefScale = FMath::Clamp(static_cast<double>(Relief), 0.0, 0.2);
	const double SafeTerrainBlend = FMath::Clamp(static_cast<double>(TerrainBlend), 0.0, 1.0);
	const double MeanRadius = (SafeRadii.X + SafeRadii.Y + SafeRadii.Z) / 3.0;

	FRandomStream Random(Seed);
	const double OffsetX = Random.FRandRange(-256.f, 256.f);
	const double OffsetY = Random.FRandRange(-256.f, 256.f);
	const double OffsetZ = Random.FRandRange(-256.f, 256.f);
	const FVector NoiseOffset(OffsetX, OffsetY, OffsetZ);
	TArray<FAsteroidCrater> Craters;
	const int32 SafeCraterCount = FMath::Clamp(CraterCount, 0, 32);
	Craters.Reserve(SafeCraterCount);
	for (int32 Index = 0; Index < SafeCraterCount; ++Index)
	{
		const double SizeT = FMath::Pow(static_cast<double>(Random.FRand()), 1.7);
		const double CraterRadius = FMath::Lerp(0.032, 0.17, SizeT);
		const double FlatFloor = SizeT > 0.55 ? Random.FRandRange(0.55, 0.78) : Random.FRandRange(0.85, 1.0);
		const double CentralPeak = SizeT > 0.65 ? Random.FRandRange(0.35, 0.85) : 0.0;
		const double Erosion = Random.FRandRange(0.0, 0.85);
		Craters.Add({Random.VRand(), FMath::Square(CraterRadius), Random.FRandRange(0.24f, 0.82f), FlatFloor, CentralPeak, Erosion});
	}

	for (int32 Index = 1; Index < SafeCraterCount; Index += 3)
	{
		FAsteroidCrater& Satellite = Craters[Index];
		const FAsteroidCrater& Primary = Craters[Index - 1];
		if (Satellite.Direction.Z > 0.8 || Primary.Direction.Z > 0.65) continue;
		const FVector Tangent = FVector::VectorPlaneProject(Satellite.Direction, Primary.Direction).GetSafeNormal();
		const double OffsetAngle = FMath::Sqrt(Primary.RadiusSquared) * 1.4;
		Satellite.Direction = (Primary.Direction + Tangent * OffsetAngle).GetSafeNormal();
		Satellite.RadiusSquared = Primary.RadiusSquared * 0.22;
		Satellite.Depth = Primary.Depth * 0.55;
		Satellite.FlatFloor = 0.92;
		Satellite.CentralPeak = 0.0;
	}

	TArray<FPlane> Fractures;
	Fractures.Reserve(14);
	for (int32 Index = 0; Index < 14; ++Index)
	{
		const FVector Axis = Random.VRand();
		const double Depth = Random.FRandRange(0.45, 0.96);
		Fractures.Emplace(Axis, 1.0 - ReliefScale * Depth);
	}

	BaseRadii = SafeRadii;
	GridSize = FaceResolution;
	const FVector ScaledRadii = SafeRadii * ActorScale.GetAbs();
	RouteRadius = (ScaledRadii.X + ScaledRadii.Y + ScaledRadii.Z) / 3.0;
	HalfWidth = ScaledRadii.GetMin() > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(RoadWidth * 0.5, 0.0, RouteRadius * 0.08) : 0.0;
	PadRadius = FMath::Clamp(BuildingPadRadius, 0.0, RouteRadius * 0.14);
	BendPhase = OffsetX;
	constexpr double PadAngle = 0.70;
	const double PadBend = GetBend(PadAngle);
	PadUp = (FVector::UpVector * FMath::Cos(PadAngle) + RouteForward * FMath::Sin(PadAngle)) * FMath::Cos(PadBend)
		+ RouteRight * FMath::Sin(PadBend);
	const auto RoadElevation = [ReliefScale, NoiseOffset](const FVector& Up)
	{
		return 1.0 + ReliefScale * 0.42 * FMath::PerlinNoise3D(Up * 3.1 + NoiseOffset);
	};
	const double PadHeight = HalfWidth > 0.0 ? RoadElevation(PadUp) / (PadUp / ScaledRadii).Size() : 0.0;

	Vertices.Reserve(6 * VerticesPerFace);
	Normals.AddZeroed(6 * VerticesPerFace);
	TMap<FIntVector, int32> BorderVertices;
	TArray<TPair<int32, int32>> Seams;
	UVs.Reserve(6 * VerticesPerFace);
	Tangents.Reserve(6 * VerticesPerFace);
	Colors.Reserve(6 * VerticesPerFace);
	TArray<float> LowlandFactors;
	LowlandFactors.Reserve(6 * VerticesPerFace);
	TArray<float> RockBoosts;
	RockBoosts.Reserve(6 * VerticesPerFace);
	TArray<float> DustMasks;
	DustMasks.Reserve(6 * VerticesPerFace);
	Triangles.Reserve(6 * FaceResolution * FaceResolution * 6);

	for (int32 FaceIndex = 0; FaceIndex < 6; ++FaceIndex)
	{
		const FCubeFace& Face = Faces[FaceIndex];
		const int32 BaseIndex = Vertices.Num();
		for (int32 Y = 0; Y <= FaceResolution; ++Y)
		{
			const double V = static_cast<double>(Y) / FaceResolution;
			for (int32 X = 0; X <= FaceResolution; ++X)
			{
				const double U = static_cast<double>(X) / FaceResolution;
				const FVector CubePoint = Face.Normal * FaceResolution + Face.U * (2 * X - FaceResolution) + Face.V * (2 * Y - FaceResolution);
				const int32 Index = Vertices.Num();
				if (X == 0 || X == FaceResolution || Y == 0 || Y == FaceResolution)
				{
					const FIntVector Key(CubePoint);
					if (const int32* Shared = BorderVertices.Find(Key))
					{
						Seams.Emplace(Index, *Shared);
						Vertices.Add(FVector(Vertices[*Shared]));
						UVs.Emplace(U, V);
						LowlandFactors.Add(float(LowlandFactors[*Shared]));
						RockBoosts.Add(float(RockBoosts[*Shared]));
						DustMasks.Add(float(DustMasks[*Shared]));
						continue;
					}
					BorderVertices.Add(Key, Index);
				}
				double Lowland = 0.0;
				double RockBoost = 0.0;
				const FVector Direction = CubePoint.GetSafeNormal();
				FVector Position = GetPosition(Direction, SafeRadii, ReliefScale, SafeTerrainBlend, MeanRadius, NoiseOffset, Craters, Fractures, Lowland, RockBoost);
				double Dust = 0.0;
				if (HalfWidth > 0.0)
				{
					const FVector ScaledPoint = Direction * ScaledRadii;
					const FVector Up = ScaledPoint.GetSafeNormal();
					const FRouteSample Sample = SampleRoute(Up);
					const double FromStart = RouteRadius * FMath::Acos(FMath::Clamp(Up.Z, -1.0, 1.0));
					const double Grade = FMath::SmoothStep(8500.0, 12000.0, FromStart);
					const double Shoulder = Sample.RoadDistance - HalfWidth;
					const double Edge = Sample.PadDistance - PadRadius;
					const double RoadBlend = 1.0 - FMath::SmoothStep(0.0, 2000.0, Shoulder);
					const double PadBlend = PadRadius > 0.0 ? 1.0 - FMath::SmoothStep(0.0, 1600.0, Edge) : 0.0;
					if (RoadBlend > 0.0)
					{
						Position = FMath::Lerp(Position, Direction * SafeRadii * RoadElevation(Up), Grade * RoadBlend);
					}
					if (PadBlend > 0.0 && Up.Dot(PadUp) > 0.5)
					{
						const FVector PlanePoint = Direction * SafeRadii * (PadHeight / ScaledPoint.Dot(PadUp));
						Position = FMath::Lerp(Position, PlanePoint, Grade * PadBlend);
					}
					const double TrackGrade = FMath::SmoothStep(600.0, 2000.0, FromStart);
					const double PadSuppress = PadRadius > 0.0 ? FMath::SmoothStep(-PadRadius * 0.1, 350.0, Edge) : 1.0;
					const double RoadCore = (1.0 - FMath::SmoothStep(-HalfWidth * 0.15, 160.0, Shoulder)) * TrackGrade * PadSuppress;
					const double LateralT = Sample.RoadDistance / HalfWidth;
					const double RutDelta = (LateralT - 0.42) / 0.17;
					const double RutProfile = FMath::Exp(-RutDelta * RutDelta) * RoadCore;
					const double BermDelta = (Shoulder - 110.0) / 160.0;
					const double BermProfile = FMath::Exp(-BermDelta * BermDelta) * TrackGrade * PadSuppress;
					if (RutProfile > 0.001 || BermProfile > 0.001)
					{
						const double Angle = FMath::Atan2(Up.Dot(RouteForward), Up.Z);
						const double ArcLength = Angle * RouteRadius;
						const double WidthScale = FMath::Clamp(HalfWidth / 300.0, 0.25, 1.0);
						const double TreadRipple = 2.5 * FMath::Sin(ArcLength * 0.045) * RutProfile;
						const double WorldHeightDelta = (BermProfile * 22.0 - RutProfile * 14.0 + TreadRipple) * WidthScale;
						const double LocalToWorldRadial = ScaledPoint.Size() / FMath::Max(1.0, (Direction * SafeRadii).Size());
						Position += Direction * (WorldHeightDelta / FMath::Max(UE_KINDA_SMALL_NUMBER, LocalToWorldRadial));
					}
					const double TrackDust = FMath::Clamp(
						(1.0 - FMath::SmoothStep(-HalfWidth * 0.45, 240.0, Shoulder)) * TrackGrade + BermProfile * 0.35,
						0.0, 1.0);
					Dust = FMath::Max(TrackDust, PadRadius > 0.0 ? 0.65 * (1.0 - FMath::SmoothStep(0.0, 450.0, Edge)) : 0.0);
				}
				Vertices.Add(Position);
				DustMasks.Add(static_cast<float>(Dust));
				UVs.Emplace(U, V);
				LowlandFactors.Add(static_cast<float>(Lowland));
				RockBoosts.Add(static_cast<float>(RockBoost));
			}
		}

		for (int32 Y = 0; Y < FaceResolution; ++Y)
		{
			for (int32 X = 0; X < FaceResolution; ++X)
			{
				const int32 A = BaseIndex + Y * Side + X;
				const int32 B = A + 1;
				const int32 C = A + Side;
				const int32 D = C + 1;
				Triangles.Append({A, C, B, B, C, D});
			}
		}
	}

	for (int32 Index = 0; Index < Triangles.Num(); Index += 3)
	{
		const int32 A = Triangles[Index];
		const int32 B = Triangles[Index + 1];
		const int32 C = Triangles[Index + 2];
		const FVector Normal = FVector::CrossProduct(Vertices[C] - Vertices[A], Vertices[B] - Vertices[A]);
		Normals[A] += Normal;
		Normals[B] += Normal;
		Normals[C] += Normal;
	}

	for (const auto& Seam : Seams)
	{
		Normals[Seam.Value] += Normals[Seam.Key];
	}
	for (const auto& Seam : Seams)
	{
		Normals[Seam.Key] = Normals[Seam.Value];
	}

	for (int32 Index = 0; Index < Vertices.Num(); ++Index)
	{
		const int32 X = Index % Side;
		const FVector AlongU = Vertices[X == FaceResolution ? Index : Index + 1] - Vertices[X == 0 ? Index : Index - 1];
		Normals[Index].Normalize();
		Tangents.Emplace(FVector::VectorPlaneProject(AlongU, Normals[Index]).GetSafeNormal(), false);
		const FVector PositionNormal = (Vertices[Index] / (SafeRadii * SafeRadii)).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER * UE_DOUBLE_SMALL_NUMBER);
		const double Slope = 1.0 - FMath::Clamp(FVector::DotProduct(Normals[Index], PositionNormal), 0.0, 1.0);
		const float SlopeRock = static_cast<float>(FMath::Clamp(FMath::SmoothStep(0.025, 0.24, Slope), 0.0, 1.0));
		const float RockWeight = FMath::Clamp(FMath::Max(SlopeRock, RockBoosts[Index] * 0.72f), 0.0f, 1.0f);
		const float SandWeight = static_cast<float>(FMath::Clamp(LowlandFactors[Index] * (1.0 - RockWeight) * SafeTerrainBlend, 0.0, 1.0 - RockWeight));
		const FLinearColor Ground(RockWeight, SandWeight, 1.0f - RockWeight - SandWeight, 1.0f);
		Colors.Add(FMath::Lerp(Ground, FLinearColor::Green, DustMasks[Index]));
	}
}

bool FNGPlayableAsteroidMesh::ProjectToSurface(const FVector& LocalRay, FVector& Point, FVector& Normal) const
{
	const FVector Ray = LocalRay / BaseRadii;
	const double Largest = Ray.GetAbsMax();
	if (Largest < UE_DOUBLE_SMALL_NUMBER || GridSize == 0) return false;

	const FVector Cube = Ray / Largest;
	int32 FaceIndex = 0;
	for (int32 Index = 1; Index < 6; ++Index)
	{
		if (Cube.Dot(Faces[Index].Normal) > Cube.Dot(Faces[FaceIndex].Normal)) FaceIndex = Index;
	}
	const FCubeFace& Face = Faces[FaceIndex];
	const double U = (Cube.Dot(Face.U) + 1.0) * 0.5 * GridSize;
	const double V = (Cube.Dot(Face.V) + 1.0) * 0.5 * GridSize;
	const int32 X = FMath::Clamp(FMath::FloorToInt(U), 0, GridSize - 1);
	const int32 Y = FMath::Clamp(FMath::FloorToInt(V), 0, GridSize - 1);
	const int32 Cell = (FaceIndex * GridSize + Y) * GridSize + X;
	const int32 Offset = Cell * 6 + (U - X + V - Y > 1.0 ? 3 : 0);
	const FVector& A = Vertices[Triangles[Offset]];
	const FVector& B = Vertices[Triangles[Offset + 1]];
	const FVector& C = Vertices[Triangles[Offset + 2]];
	Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
	const double Denominator = Normal.Dot(LocalRay);
	if (Denominator <= UE_DOUBLE_SMALL_NUMBER) return false;
	Point = LocalRay * (Normal.Dot(A) / Denominator);
	return true;
}
