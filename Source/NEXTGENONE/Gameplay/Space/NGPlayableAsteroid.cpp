#include "Gameplay/Space/NGPlayableAsteroid.h"

#include "Engine/CollisionProfile.h"
#include "Gameplay/Gravity/NGGravitySourceComponent.h"
#include "Gameplay/Inventory/NGInventoryBox.h"
#include "Gameplay/Space/NGPlanetNavComponent.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "Math/RandomStream.h"
#include "Math/RotationMatrix.h"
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
	if (HasAuthority())
	{
		SpawnResourceDeposits();
	}
}

void ANGPlayableAsteroid::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyResourceDeposits();
	Super::EndPlay(EndPlayReason);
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

FNGPlayableAsteroidSurfaceSample ANGPlayableAsteroid::SampleSurfaceAt(const FVector& WorldLocation, const FVector& SurfaceNormal) const
{
	FNGPlayableAsteroidSurfaceSample Sample;
	const FVector LocalPos = GetActorTransform().InverseTransformPosition(WorldLocation);
	const FVector SafeRadii = Radii.GetAbs().ComponentMax(FVector(1.0));
	const FVector Direction = (LocalPos / SafeRadii).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER * UE_DOUBLE_SMALL_NUMBER);
	if (Direction.IsNearlyZero()) return Sample;

	const FNGPlayableAsteroidRouteMetrics Route = FNGPlayableAsteroidMesh::EvaluateRouteAtDirection(
		Direction, SafeRadii, GetActorScale3D(), Seed, RoadWidth, BuildingPadRadius);

	Sample.RoadMask = static_cast<float>(FMath::Clamp(Route.RoadMask, 0.0, 1.0));
	Sample.RutMask = static_cast<float>(FMath::Clamp(Route.RutMask, 0.0, 1.0));
	Sample.BermMask = static_cast<float>(FMath::Clamp(Route.BermMask, 0.0, 1.0));
	Sample.PadMask = static_cast<float>(FMath::Clamp(Route.PadMask, 0.0, 1.0));

	const FVector RadialUp = (WorldLocation - GetActorLocation()).GetSafeNormal();
	const FVector SafeNormal = SurfaceNormal.IsNearlyZero() ? RadialUp : SurfaceNormal.GetSafeNormal();
	const double Slope = 1.0 - FMath::Clamp(FVector::DotProduct(SafeNormal, RadialUp), 0.0, 1.0);
	const float RockFactor = static_cast<float>(FMath::Clamp(FMath::SmoothStep(0.03, 0.22, Slope), 0.0, 1.0));

	// Off-road: flat regolith is soft and slightly loose; steep rock is hard and firm.
	float Softness = FMath::Lerp(0.82f, 0.14f, RockFactor);
	float Traction = FMath::Lerp(0.88f, 1.0f, RockFactor);

	// Compacted lunar rover road deck: confident traction, still dusty enough for tracks & puffs.
	Softness = FMath::Lerp(Softness, 0.66f, Sample.RoadMask);
	Traction = FMath::Lerp(Traction, 1.08f, Sample.RoadMask);

	// Packed rover wheel ruts: highest traction along the corridor.
	Softness = FMath::Lerp(Softness, 0.54f, Sample.RutMask);
	Traction = FMath::Lerp(Traction, 1.15f, Sample.RutMask);

	// Displaced regolith berms along road shoulders: deepest soft dust, looser footing.
	const float BermWeight = Sample.BermMask * (1.f - Sample.PadMask);
	Softness = FMath::Lerp(Softness, 1.0f, BermWeight);
	Traction = FMath::Lerp(Traction, 0.80f, BermWeight);

	// Hardened building/landing pad: firm footing, light surface dust.
	Softness = FMath::Lerp(Softness, 0.26f, Sample.PadMask);
	Traction = FMath::Lerp(Traction, 1.16f, Sample.PadMask);

	Sample.RegolithSoftness = FMath::Clamp(Softness, 0.f, 1.f);
	Sample.TractionScale = FMath::Clamp(Traction, 0.5f, 1.35f);
	return Sample;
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

void ANGPlayableAsteroid::DestroyResourceDeposits()
{
	for (const TWeakObjectPtr<ANGInventoryBox>& Node : SpawnedResourceNodes)
	{
		if (ANGInventoryBox* Box = Node.Get())
		{
			Box->Destroy();
		}
	}
	SpawnedResourceNodes.Reset();
}

void ANGPlayableAsteroid::SpawnResourceDeposits()
{
	DestroyResourceDeposits();
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || ResourceDeposits.IsEmpty()) return;

	int32 TotalNodes = 0;
	for (const FNGPlayableAsteroidResourceDeposit& Deposit : ResourceDeposits)
	{
		if (Deposit.ItemClass && Deposit.NodeCount > 0)
		{
			TotalNodes += Deposit.NodeCount;
		}
	}
	if (TotalNodes <= 0) return;

	TArray<int32> DepositIndices;
	DepositIndices.Reserve(TotalNodes);
	for (int32 DepositIdx = 0; DepositIdx < ResourceDeposits.Num(); ++DepositIdx)
	{
		const FNGPlayableAsteroidResourceDeposit& Deposit = ResourceDeposits[DepositIdx];
		if (!Deposit.ItemClass || Deposit.NodeCount <= 0) continue;
		for (int32 Count = 0; Count < Deposit.NodeCount; ++Count)
		{
			DepositIndices.Add(DepositIdx);
		}
	}

	FRandomStream Rng(Seed ^ 0x5EED421);
	for (int32 i = DepositIndices.Num() - 1; i > 0; --i)
	{
		const int32 SwapIdx = Rng.RandRange(0, i);
		DepositIndices.Swap(i, SwapIdx);
	}

	const FVector Origin = GetActorLocation();
	const double MaxRadius = (Radii.GetAbs().ComponentMax(FVector(1.0)) * GetActorScale3D().GetAbs()).GetAbsMax() * (1.0 + Relief) + 2500.0;
	const double Phase = Rng.FRandRange(0.0, 2.0 * UE_DOUBLE_PI);
	const int32 CandidateTotal = DepositIndices.Num();

	FCollisionQueryParams Query(SCENE_QUERY_STAT(AsteroidResourceScatter), true);
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);

	for (int32 Slot = 0; Slot < CandidateTotal; ++Slot)
	{
		const FNGPlayableAsteroidResourceDeposit& Deposit = ResourceDeposits[DepositIndices[Slot]];
		const double Z = 1.0 - 2.0 * (Slot + 0.5) / CandidateTotal;
		const double Angle = Phase + Slot * 2.399963229728653;
		const double Ring = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
		FVector Dir(Ring * FMath::Cos(Angle), Ring * FMath::Sin(Angle), Z);
		Dir = (Dir + Rng.VRand() * (0.8 / FMath::Sqrt(static_cast<double>(CandidateTotal)))).GetSafeNormal();

		FHitResult Hit;
		const FVector TraceStart = Origin + Dir * MaxRadius;
		const FVector TraceEnd = Origin + Dir * (MaxRadius * 0.25);
		if (!World->LineTraceSingleByObjectType(Hit, TraceStart, TraceEnd, ObjParams, Query)
			|| !Hit.IsValidBlockingHit() || Hit.GetActor() != this)
		{
			continue;
		}

		// Keep the rover road and landing/building pad clear of resource nodes.
		const FNGPlayableAsteroidSurfaceSample Sample = SampleSurfaceAt(Hit.ImpactPoint, Hit.ImpactNormal);
		if (Sample.RoadMask > 0.25f || Sample.PadMask > 0.25f)
		{
			continue;
		}

		const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
		FVector Forward = FRotationMatrix::MakeFromZ(Normal).GetUnitAxis(EAxis::X);
		Forward = Forward.RotateAngleAxis(Rng.FRandRange(0.0, 360.0), Normal);
		const FTransform SpawnTransform(
			FRotationMatrix::MakeFromZX(Normal, Forward).ToQuat(),
			Hit.ImpactPoint + Normal * 8.0,
			FVector(FMath::Clamp(Deposit.MeshScale, 0.1f, 5.f)));

		ANGInventoryBox* Node = World->SpawnActorDeferred<ANGInventoryBox>(ANGInventoryBox::StaticClass(), SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Node) continue;

		if (!Deposit.DepositTitle.IsEmpty())
		{
			Node->Title = Deposit.DepositTitle;
		}
		if (Deposit.Mesh && Node->Mesh)
		{
			Node->Mesh->SetStaticMesh(Deposit.Mesh);
		}
		const int32 MinAmt = FMath::Max(1, Deposit.MinAmount);
		const int32 MaxAmt = FMath::Max(MinAmt, Deposit.MaxAmount);
		FNGInventorySlotState ItemSlot;
		ItemSlot.Item.ItemClass = Deposit.ItemClass;
		ItemSlot.Item.Count = Rng.RandRange(MinAmt, MaxAmt);
		Node->InitialContents.Reset();
		Node->InitialContents.Add(ItemSlot);
		Node->FinishSpawning(SpawnTransform);
		SpawnedResourceNodes.Add(Node);
	}
}
