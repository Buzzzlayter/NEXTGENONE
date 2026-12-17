#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

struct FNGPlayableAsteroidMesh
{
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<int32> Triangles;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;
	TArray<FLinearColor> Colors;

	void Generate(const FVector& Radii, int32 Resolution, int32 Seed, float Relief, int32 CraterCount, float TerrainBlend = 1.f,
		const FVector& ActorScale = FVector::OneVector, double RoadWidth = 0.0, double BuildingPadRadius = 0.0);

	bool ProjectToSurface(const FVector& LocalRay, FVector& Point, FVector& Normal) const;
	bool IsClearOfRoute(const FVector& ScaledPosition, double Clearance) const;

private:
	struct FRouteSample
	{
		double RoadDistance;
		double PadDistance;
	};

	double GetBend(double Angle) const;
	FRouteSample SampleRoute(const FVector& Direction) const;

	double RouteRadius = 0.0;
	double BendPhase = 0.0;
	double HalfWidth = 0.0;
	double PadRadius = 0.0;
	FVector PadUp = FVector::UpVector;
	FVector BaseRadii = FVector::OneVector;
	int32 GridSize = 0;
};
