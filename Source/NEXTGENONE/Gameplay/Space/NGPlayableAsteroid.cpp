#include "Gameplay/Space/NGPlayableAsteroid.h"

#include "Engine/CollisionProfile.h"
#include "Gameplay/Gravity/NGGravitySourceComponent.h"
#include "Gameplay/Space/NGPlanetNavComponent.h"
#include "Gameplay/Space/NGPlayableAsteroidGeology.h"
#include "Gameplay/Space/NGPlayableAsteroidMesh.h"
#include "Gameplay/Space/NGPlayableAsteroidScatter.h"
#include "Gameplay/Space/NGTerrainMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

ANGPlayableAsteroid::ANGPlayableAsteroid()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UNGTerrainMeshComponent>(TEXT("AsteroidMesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Static);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->bUseComplexAsSimpleCollision = true;

	GravitySource = CreateDefaultSubobject<UNGRadialGravityComponent>(TEXT("GravitySource"));
	GravitySource->SetupAttachment(Mesh);
	GravitySource->SetMobility(EComponentMobility::Static);
	GravitySource->bZeroGravityOutside = true;

	PlanetNav = CreateDefaultSubobject<UNGPlanetNavComponent>(TEXT("PlanetNav"));
}

void ANGPlayableAsteroid::PreRegisterAllComponents()
{
	Super::PreRegisterAllComponents();
	ConfigureGravity();
}

void ANGPlayableAsteroid::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildMesh();
}

void ANGPlayableAsteroid::BeginPlay()
{
	Super::BeginPlay();
	BuildMesh();
	if (PlanetNav && !PlanetNav->IsBuilt())
	{
		RebuildPlanetNav();
	}
}

#if WITH_EDITOR
void ANGPlayableAsteroid::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!BakedSurface && !IsTemplate() && GetWorld() && GetWorld()->WorldType == EWorldType::Editor && LastResolution == 0)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
		{
			if (HasActorRegisteredAllComponents() && !IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown)
			{
				BuildMesh();
			}
			return false;
		}));
	}
}
#endif

double ANGPlayableAsteroid::GetExclusionRadius() const
{
	const double MaximumRadius = (Radii.GetAbs().ComponentMax(FVector(1.0)) * GetActorScale3D()).GetAbsMax();
	return MaximumRadius * (1.0 + FMath::Clamp(Relief, 0.f, 0.2f)) + FMath::Max(0.0, ExclusionPadding);
}

void ANGPlayableAsteroid::ConfigureSatellite(const ANGPlayableAsteroid& Home, int32 Variant)
{
	Material = Home.Material;
	Geology = Home.Geology;
	Seed = Home.Seed ^ (Variant * 7823);
	Resolution = 64;
	Radii = Variant == 1 ? FVector(15500, 14000, 13000) : FVector(21000, 18000, 17500);
}

void ANGPlayableAsteroid::ConfigureGravity()
{
	GravitySource->Configure(Radii, Relief, SurfaceGravityScale, GravityFalloffDistance);
}

void ANGPlayableAsteroid::GenerateSurface(FNGPlayableAsteroidMesh& Surface, int32 SurfaceResolution) const
{
	Surface.Generate(Radii, SurfaceResolution, Seed, Relief, CraterCount, TerrainBlend, GetActorScale3D(), RoadWidth, BuildingPadRadius);
}

void ANGPlayableAsteroid::RebuildPlanetNav()
{
	if (!PlanetNav) return;
	FNGPlayableAsteroidMesh NavSurface;
	GenerateSurface(NavSurface, FMath::Clamp(PlanetNav->GridResolution, 16, 128));
	PlanetNav->BuildFromSurface(NavSurface, Radii, Relief, GravityFalloffDistance, BakedSurface ? BakedOutcrops : Outcrops);
}

void ANGPlayableAsteroid::BuildMesh(bool bForce)
{
	ConfigureGravity();
	if (BakedSurface)
	{
		if (PlanetNav && !PlanetNav->IsBuilt())
		{
			RebuildPlanetNav();
		}
		return;
	}
	Mesh->SetMaterial(0, Material);
	if (!bForce && Mesh->GetNumSections() > 0 && LastSeed == Seed && LastRadii == Radii && LastResolution == Resolution
		&& LastRelief == Relief && LastCraterCount == CraterCount && LastTerrainBlend == TerrainBlend
		&& LastRoadWidth == RoadWidth && LastBuildingPadRadius == BuildingPadRadius
		&& LastClusterCount == ClusterCount && LastGeology.Get() == Geology && LastScale == GetActorScale3D())
	{
		return;
	}

	FNGPlayableAsteroidMesh GeneratedMesh;
	GenerateSurface(GeneratedMesh, FMath::Clamp(Resolution, 8, 256));
	Mesh->CreateMeshSection_LinearColor(0, GeneratedMesh.Vertices, GeneratedMesh.Triangles, GeneratedMesh.Normals,
		GeneratedMesh.UVs, GeneratedMesh.Colors, GeneratedMesh.Tangents, true, false);
	LastSeed = Seed;
	LastRadii = Radii;
	LastResolution = Resolution;
	LastRelief = Relief;
	LastCraterCount = CraterCount;
	LastTerrainBlend = TerrainBlend;
	LastRoadWidth = RoadWidth;
	LastBuildingPadRadius = BuildingPadRadius;
	LastClusterCount = ClusterCount;
	LastGeology = Geology;
	LastScale = GetActorScale3D();
	BuildOutcrops(GeneratedMesh, false);
	RebuildPlanetNav();
}

void ANGPlayableAsteroid::BuildOutcrops(const FNGPlayableAsteroidMesh& Surface, bool bBake)
{
	for (UInstancedStaticMeshComponent* Component : Outcrops)
	{
		if (IsValid(Component)) Component->DestroyComponent();
	}
	Outcrops.Reset();
	if (ClusterCount <= 0 || !Geology) return;

	const auto& Cliffs = ObjectPtrDecay(Geology->CliffMeshes);
	const auto& Rocks = ObjectPtrDecay(Geology->RockMeshes);
	const auto& Minerals = ObjectPtrDecay(Geology->MineralMeshes);
	TArray<UStaticMesh*> Assets = Cliffs;
	Assets.Append(Rocks);
	Assets.Append(Minerals);
	const int32 DecorationStart = Assets.Num();
	Assets.Append(Rocks);
	TArray<TArray<FTransform>> Groups;
	NGPlayableAsteroidScatter::Generate(Surface, GetActorScale3D(), Seed, FMath::Min(300, ClusterCount), Cliffs, Rocks, Minerals, Groups);
	for (int32 Index = 0; Index < Groups.Num(); ++Index)
	{
		if (Groups[Index].IsEmpty()) continue;
		UStaticMesh* Asset = Assets[Index];
		UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(this, NAME_None,
			bBake ? RF_Transactional : RF_Transient | RF_DuplicateTransient);
		Instances->SetupAttachment(Mesh);
		Instances->SetAbsolute(false, false, true);
		Instances->SetMobility(EComponentMobility::Static);
		Instances->SetStaticMesh(Asset);
		Instances->SetCanEverAffectNavigation(false);
		const bool bDecorative = Index >= DecorationStart;
		Instances->SetCollisionProfileName(bDecorative ? UCollisionProfile::NoCollision_ProfileName : UCollisionProfile::BlockAll_ProfileName);
		if (bDecorative) Instances->SetCullDistances(0, 10000);
		Instances->AddInstances(Groups[Index], false, false, false);
		if (bBake)
		{
#if WITH_EDITORONLY_DATA
			Instances->bHasPerInstanceHitProxies = true;
#endif
			AddInstanceComponent(Instances);
			BakedOutcrops.Add(Instances);
		}
		else
		{
			Outcrops.Add(Instances);
		}
		Instances->RegisterComponent();
	}
}
