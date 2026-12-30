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

	double GetDisplacement(const FVector& Direction, const FVector& Offset, const TArray<FAsteroidCrater>& Craters)
	{
		const double Broad = FMath::PerlinNoise3D(Direction * 3.1 + Offset);
		const double Mid = FMath::PerlinNoise3D(Direction * 8.7 - Offset * 0.63);
		const double Fine = FMath::PerlinNoise3D(Direction * 22.0 + Offset * 0.37);
		double Height = Broad * 0.45 + Mid * 0.23 + Fine * 0.10;
		for (const FAsteroidCrater& Crater : Craters)
		{
			const double DistanceSquared = 2.0 * (1.0 - FVector::DotProduct(Direction, Crater.Direction));
			if (DistanceSquared >= Crater.RadiusSquared * 1.32 * 1.32)
			{
				continue;
			}
			const double Distance = FMath::Sqrt(FMath::Max(0.0, DistanceSquared / Crater.RadiusSquared));
			const double Bowl = 1.0 - FMath::SmoothStep(0.32, 0.94, Distance);
			const double Rim = FMath::SmoothStep(0.68, 0.98, Distance) * (1.0 - FMath::SmoothStep(0.98, 1.32, Distance));
			Height += Crater.Depth * (Rim * 0.34 - Bowl * 0.72);
		}
		return FMath::Clamp(Height, -1.0, 1.0);
	}

	double GetLandscapeDisplacement(const FVector& Direction, const FVector& Offset, double& OutLowland)
	{
		const double Continental = FMath::PerlinNoise3D(Direction * 2.0 + Offset * 0.41);
		const double BasinNoise = FMath::PerlinNoise3D(Direction * 4.8 - Offset * 0.57);
		const double RidgeNoise = FMath::PerlinNoise3D(Direction * 7.5 + Offset * 0.83);
		const double Fine = FMath::PerlinNoise3D(Direction * 16.0 - Offset * 0.29);
		const double Ridge = 1.0 - FMath::Abs(RidgeNoise);
		const double FoldedRidge = FMath::Pow(FMath::Max(0.0, Ridge), 1.55);
		const double Level = (Continental * 0.65 + BasinNoise * 0.26) * 6.0;
		const double Step = FMath::FloorToDouble(Level);
		const double Terraced = (Step + FMath::SmoothStep(0.35, 0.65, Level - Step)) / 6.0;
		const double Basin = FMath::SmoothStep(0.18, 0.76, -(Continental * 0.68 + BasinNoise * 0.32));
		const double Plateau = FMath::SmoothStep(-0.15, 0.36, Continental) * (1.0 - FMath::SmoothStep(0.52, 0.92, Continental));
		OutLowland = FMath::Clamp(Basin * (1.0 - FMath::SmoothStep(-0.15, 0.45, RidgeNoise)), 0.0, 1.0);
		const double Height = Terraced * 0.94 + (FoldedRidge - 0.65) * 0.68 + Plateau * 0.12 - Basin * 0.36 + Fine * 0.07;
		return FMath::Clamp(Height, -1.0, 1.0);
	}

	FVector GetPosition(const FVector& Direction, const FVector& Radii, double ReliefScale, double TerrainBlend,
		double MeanRadius, const FVector& Offset, const TArray<FAsteroidCrater>& Craters,
		const TArray<FPlane>& Fractures, double& OutLowland)
	{
		const double Legacy = GetDisplacement(Direction, Offset, Craters);
		const double Landscape = GetLandscapeDisplacement(Direction, Offset, OutLowland);
		const double SurfaceDistance = FMath::Acos(FMath::Clamp(Direction.Z, -1.0, 1.0)) * MeanRadius;
		const double NorthBlend = FMath::SmoothStep(8500.0, 12000.0, SurfaceDistance);
		const double Height = FMath::Lerp(Legacy, Landscape + Legacy * 0.35, TerrainBlend * NorthBlend);
		double RadiusFactor = 1.0 + FMath::Clamp(Height, -1.0, 1.0) * ReliefScale;
		if (NorthBlend > 0.0 && ReliefScale > 0.0)
		{
			const double Mass = FMath::PerlinNoise3D(Direction * 1.65 + Offset * 0.71);
			double BrokenRadius = 1.0 + ReliefScale * (Mass * 0.95 + Height * 0.82);
			for (const FPlane& Cut : Fractures)
			{
				const double Facing = FVector::DotProduct(Direction, Cut);
				if (Facing * BrokenRadius > Cut.W)
				{
					BrokenRadius = Cut.W / Facing;
				}
			}
			BrokenRadius += ReliefScale * Legacy * 0.16;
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
		Craters.Add({Random.VRand(), FMath::Square(static_cast<double>(Random.FRandRange(0.035f, 0.15f))), Random.FRandRange(0.20f, 0.75f)});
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
						DustMasks.Add(float(DustMasks[*Shared]));
						continue;
					}
					BorderVertices.Add(Key, Index);
				}
				double Lowland = 0.0;
				const FVector Direction = CubePoint.GetSafeNormal();
				FVector Position = GetPosition(Direction, SafeRadii, ReliefScale, SafeTerrainBlend, MeanRadius, NoiseOffset, Craters, Fractures, Lowland);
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
					const double TrackDust = (1.0 - FMath::SmoothStep(-HalfWidth * 0.45, 240.0, Shoulder))
						* FMath::SmoothStep(600.0, 2000.0, FromStart);
					Dust = FMath::Max(TrackDust, PadRadius > 0.0 ? 0.65 * (1.0 - FMath::SmoothStep(0.0, 450.0, Edge)) : 0.0);
				}
				Vertices.Add(Position);
				DustMasks.Add(static_cast<float>(Dust));
				UVs.Emplace(U, V);
				LowlandFactors.Add(static_cast<float>(Lowland));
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
		const float RockWeight = static_cast<float>(FMath::Clamp(FMath::SmoothStep(0.025, 0.24, Slope), 0.0, 1.0));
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
