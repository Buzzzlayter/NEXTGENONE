#include "Gameplay/Space/NGCelestialBody.h"
#include "Gameplay/Gravity/NGGravitySourceComponent.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Gameplay/Space/NGTerrainMeshComponent.h"

namespace
{
	struct FImpactCrater
	{
		FVector Direction;
		double ChordRadiusSquared;
		double Strength;
	};

	double GetTerrainHeight(const FVector& Direction, const FVector& Offset, const TArray<FImpactCrater>& Craters)
	{
		const double Broad = FMath::PerlinNoise3D(Direction * 3.2 + Offset);
		const double Warp = FMath::PerlinNoise3D(Direction * 5.4 - Offset);
		const FVector SlopePosition = Direction * (10.0 + Warp * 2.4) + Offset;
		const double Fold = 1.0 - FMath::Abs(FMath::PerlinNoise3D(SlopePosition));
		const double BrokenRock = FMath::PerlinNoise3D(Direction * 25.0 + Offset);
		const double Fine = FMath::PerlinNoise3D(Direction * 48.0 - Offset);
		const double RangeWeight = FMath::SmoothStep(-0.15, 0.47, Broad);
		double Height = Broad * 0.8 + (FMath::Square(Fold) - 0.41) * RangeWeight * 0.9
			+ BrokenRock * 0.28 + Fine * 0.12;
		for (const FImpactCrater& Crater : Craters)
		{
			const double DistanceSquared = 2.0 * (1.0 - FVector::DotProduct(Direction, Crater.Direction));
			if (DistanceSquared >= Crater.ChordRadiusSquared * 1.69)
			{
				continue;
			}
			const double Distance = FMath::Sqrt(FMath::Max(0.0, DistanceSquared) / Crater.ChordRadiusSquared);
			const double Floor = 1.0 - FMath::SmoothStep(0.30, 0.93, Distance);
			const double Rim = FMath::SmoothStep(0.65, 0.98, Distance) * (1.0 - FMath::SmoothStep(0.98, 1.30, Distance));
			Height += Crater.Strength * (Rim * (0.50 + BrokenRock * 0.22) - Floor * 0.85);
		}
		return FMath::Clamp(Height, -1.0, 1.0);
	}
}

ANGCelestialBody::ANGCelestialBody()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyRoot"));
	SetRootComponent(BodyRoot);
}

void ANGCelestialBody::Configure(const FNGSolarBody& Appearance, const FNGPlanetTerrain* Terrain, FName BodyId, int32 BodySeed, const FVector& InSunPositionWS, bool bInUseOrbitalLighting, bool bInIsSun)
{
	check(!HasActorBegunPlay());
	AppearanceDefinition = Appearance;
	PlanetId = BodyId;
	Seed = BodySeed;
	SunPositionWS = InSunPositionWS;
	bUseOrbitalLighting = bInUseOrbitalLighting;
	bIsSun = bInIsSun;
	bGenerateTerrain = Terrain != nullptr;
	if (Terrain)
	{
		TerrainDefinition = *Terrain;
	}
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		BuildBodyVisuals();
	}
}

void ANGCelestialBody::BeginPlay()
{
	Super::BeginPlay();
	BuildBodyVisuals();
}

void ANGCelestialBody::BuildBodyVisuals()
{
	if (SurfaceVisual)
	{
		return;
	}

	const FNGSolarBody& Body = AppearanceDefinition;
	AddActorLocalRotation(FRotator(Body.AxialTilt, 0.0, 0.0));
	if (bGenerateTerrain)
	{
		GenerateSurface();
		SurfaceVisual = TerrainMesh;
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (!bGenerateTerrain)
		{
			SurfaceVisual = AddVisual(Body.Mesh, Body.Material, Body.MeshScale);
		}
		const double ReferenceRadius = Body.Mesh ? Body.Mesh->GetBounds().BoxExtent.GetMax() : 0.0;
		const float VisualScale = bGenerateTerrain && ReferenceRadius > 0.0 ? static_cast<float>(SurfaceRadius / ReferenceRadius) : Body.MeshScale;
		if (Body.CloudMaterial)
		{
			Clouds = AddVisual(Body.Mesh, Body.CloudMaterial, VisualScale * Body.CloudScaleMultiplier);
			if (Clouds)
			{
				Clouds->SetCastShadow(false);
			}
		}
		if (Body.AtmosphereMaterial)
		{
			if (UStaticMeshComponent* Atmosphere = AddVisual(Body.Mesh, Body.AtmosphereMaterial, VisualScale * Body.AtmosphereScaleMultiplier))
			{
				Atmosphere->SetCastShadow(false);
				if (UMaterialInstanceDynamic* Material = Atmosphere->CreateDynamicMaterialInstance(0))
				{
					const FVector3f SunPosition(SunPositionWS);
					Material->SetVectorParameterValue(TEXT("SunPositionWS"), FLinearColor(SunPosition.X, SunPosition.Y, SunPosition.Z, 1.f));
					Material->SetScalarParameterValue(TEXT("SurfaceRadiusCm"), static_cast<float>(ReferenceRadius * VisualScale));
				}
			}
		}
		if (Body.RingMesh)
		{
			AddVisual(Body.RingMesh, Body.RingMaterial, VisualScale * Body.RingScale, Body.RingTilt);
		}
	}

	SetActorTickEnabled((SurfaceVisual && !FMath::IsNearlyZero(Body.RotationSpeed)) ||
		(Clouds && !FMath::IsNearlyZero(Body.RotationSpeed + Body.CloudRotationSpeed)));
}

void ANGCelestialBody::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FNGSolarBody& Body = AppearanceDefinition;
	if (SurfaceVisual && !FMath::IsNearlyZero(Body.RotationSpeed))
	{
		SurfaceVisual->AddLocalRotation(FRotator(0.0, Body.RotationSpeed * DeltaSeconds, 0.0));
	}
	const float CloudSpeed = Body.RotationSpeed + Body.CloudRotationSpeed;
	if (Clouds && !FMath::IsNearlyZero(CloudSpeed))
	{
		Clouds->AddLocalRotation(FRotator(0.0, CloudSpeed * DeltaSeconds, 0.0));
	}
}

UStaticMeshComponent* ANGCelestialBody::AddVisual(UStaticMesh* Mesh, UMaterialInterface* Material, float Scale, const FRotator& Rotation)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* Visual = NewObject<UStaticMeshComponent>(this);
	Visual->SetupAttachment(BodyRoot);
	Visual->SetRelativeRotation(Rotation);
	Visual->SetRelativeScale3D(FVector(Scale));
	if (bUseOrbitalLighting)
	{
		Visual->SetLightingChannels(false, true, false);
	}
	if (bIsSun)
	{
		Visual->SetCastShadow(false);
	}
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetCanEverAffectNavigation(false);
	Visual->SetStaticMesh(Mesh);
	if (Material)
	{
		Visual->SetMaterial(0, Material);
	}
	Visual->RegisterComponent();
	return Visual;
}

void ANGCelestialBody::GenerateSurface()
{
	const FNGSolarBody& Body = AppearanceDefinition;
	const double FallbackRadius = Body.Mesh ? Body.Mesh->GetBounds().BoxExtent.GetMax() * Body.MeshScale : 10000.0;
	SurfaceRadius = FMath::Max(100.0, TerrainDefinition.Radius > 0.0 ? TerrainDefinition.Radius : FallbackRadius);
	const double ReliefHeight = SurfaceRadius * FMath::Clamp(TerrainDefinition.Relief, 0.f, 0.08f);
	const int32 LongitudeSegments = FMath::Clamp(TerrainDefinition.LongitudeSegments, 32, 256);
	const int32 LatitudeSegments = LongitudeSegments / 2;
	const int32 RowSize = LongitudeSegments + 1;
	const int32 VertexCount = RowSize * (LatitudeSegments + 1);

	FRandomStream Random(Seed);
	const double OffsetX = Random.FRandRange(-256.0, 256.0);
	const double OffsetY = Random.FRandRange(-256.0, 256.0);
	const double OffsetZ = Random.FRandRange(-256.0, 256.0);
	const FVector NoiseOffset(OffsetX, OffsetY, OffsetZ);
	const int32 CraterCount = FMath::Clamp(TerrainDefinition.ImpactCraterCount, 0, 16);
	TArray<FImpactCrater> Craters;
	Craters.Reserve(CraterCount);
	for (int32 CraterIndex = 0; CraterIndex < CraterCount; ++CraterIndex)
	{
		const FVector Direction = Random.VRand();
		const double Radius = Random.FRandRange(0.11, 0.37);
		const double Strength = Random.FRandRange(0.36, 0.92);
		Craters.Add({ Direction, FMath::Square(Radius), Strength });
	}
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;
	TArray<int32> Triangles;
	Vertices.Reserve(VertexCount);
	Normals.SetNumUninitialized(VertexCount);
	UVs.Reserve(VertexCount);
	Tangents.Reserve(VertexCount);
	Triangles.Reserve(LongitudeSegments * (LatitudeSegments - 1) * 6);

	for (int32 Latitude = 0; Latitude <= LatitudeSegments; ++Latitude)
	{
		const double V = static_cast<double>(Latitude) / LatitudeSegments;
		const double Elevation = V * UE_DOUBLE_PI;
		const bool bPole = Latitude == 0 || Latitude == LatitudeSegments;
		for (int32 Longitude = 0; Longitude <= LongitudeSegments; ++Longitude)
		{
			const double U = static_cast<double>(Longitude) / LongitudeSegments;
			const double Azimuth = Longitude == LongitudeSegments ? 0.0 : U * 2.0 * UE_DOUBLE_PI;
			const double CosAzimuth = FMath::Cos(Azimuth);
			const double SinAzimuth = FMath::Sin(Azimuth);
			const double SinElevation = bPole ? 0.0 : FMath::Sin(Elevation);
			const FVector Direction(CosAzimuth * SinElevation, SinAzimuth * SinElevation, FMath::Cos(Elevation));
			const double Radius = SurfaceRadius + ReliefHeight * GetTerrainHeight(Direction, NoiseOffset, Craters);
			Vertices.Add(Direction * Radius);
			UVs.Emplace(U, V);
			Tangents.Emplace(FVector(-SinAzimuth, CosAzimuth, 0.0), false);
		}
	}

	for (int32 Latitude = 0; Latitude <= LatitudeSegments; ++Latitude)
	{
		for (int32 Longitude = 0; Longitude <= LongitudeSegments; ++Longitude)
		{
			const int32 Index = Latitude * RowSize + Longitude;
			if (Latitude == 0 || Latitude == LatitudeSegments)
			{
				Normals[Index] = Vertices[Index].GetSafeNormal();
			}
			else
			{
				const int32 Left = (Longitude + LongitudeSegments - 1) % LongitudeSegments;
				const int32 Right = (Longitude + 1) % LongitudeSegments;
				const FVector Across = Vertices[Latitude * RowSize + Right] - Vertices[Latitude * RowSize + Left];
				const FVector Down = Vertices[Index + RowSize] - Vertices[Index - RowSize];
				Normals[Index] = FVector::CrossProduct(Down, Across).GetSafeNormal();
			}

			if (Longitude < LongitudeSegments && Latitude < LatitudeSegments)
			{
				if (Latitude > 0)
				{
					Triangles.Append({Index, Index + 1, Index + RowSize});
				}
				if (Latitude < LatitudeSegments - 1)
				{
					Triangles.Append({Index + 1, Index + RowSize + 1, Index + RowSize});
				}
			}
		}
	}

	TerrainMesh = NewObject<UNGTerrainMeshComponent>(this, TEXT("PlanetTerrain"));
	TerrainMesh->SetupAttachment(BodyRoot);
	TerrainMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	TerrainMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	TerrainMesh->SetCanEverAffectNavigation(false);
	if (bUseOrbitalLighting)
	{
		TerrainMesh->SetLightingChannels(false, true, false);
	}
	if (bIsSun)
	{
		TerrainMesh->SetCastShadow(false);
	}
	TerrainMesh->bUseComplexAsSimpleCollision = true;
	TerrainMesh->SetMaterial(0, Body.Material);
	TerrainMesh->RegisterComponent();
	TerrainMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, {}, Tangents, true);
}

void ANGPlayablePlanet::GenerateSurface()
{
	Super::GenerateSurface();
	const double Radius = GetSurfaceRadius();
	const FNGPlanetTerrain& Terrain = GetTerrainDefinition();
	UNGRadialGravityComponent* Gravity = NewObject<UNGRadialGravityComponent>(this, TEXT("PlanetGravity"));
	Gravity->SetupAttachment(GetRootComponent());
	Gravity->bZeroGravityOutside = true;
	Gravity->Configure(FVector(Radius), Terrain.Relief, Terrain.SurfaceGravityScale, Terrain.GravityFalloffDistance);
	Gravity->RegisterComponent();
}
