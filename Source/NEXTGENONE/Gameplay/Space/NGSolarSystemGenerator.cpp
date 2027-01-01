#include "Gameplay/Space/NGSolarSystemGenerator.h"

#include "Gameplay/Space/NGAsteroidBeltLayout.h"
#include "Gameplay/Space/NGCelestialBody.h"
#include "Gameplay/Space/NGPCGAsteroidPointsSettings.h"
#include "Gameplay/Space/NGPlayableAsteroid.h"
#include "Gameplay/Space/NGSolarMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Gameplay/Space/NGSolarSystemDefinition.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "EngineUtils.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Misc/Crc.h"
#include "MeshSelectors/PCGMeshSelectorWeighted.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#if WITH_EDITOR
#include "Misc/TransactionObjectEvent.h"
#include "UObject/UObjectGlobals.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogNGSolarSystem, Log, All);

namespace
{
	FVector OrbitPosition(double OrbitRadius, double Eccentricity, double PeriapsisAngle, double Inclination, double AngleDeg)
	{
		const double Angle = FMath::DegreesToRadians(AngleDeg);
		const double E = FMath::Clamp(Eccentricity, 0.0, 0.65);
		const double TrueAnomaly = Angle - FMath::DegreesToRadians(PeriapsisAngle);
		const double Radius = E > UE_SMALL_NUMBER
			? (OrbitRadius * (1.0 - E * E)) / FMath::Max(0.2, 1.0 + E * FMath::Cos(TrueAnomaly))
			: OrbitRadius;
		const FVector FlatPosition(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 0.0);
		return FlatPosition.RotateAngleAxis(Inclination, FVector::XAxisVector);
	}

	FVector OrbitPosition(const FNGSolarBody& Body)
	{
		return OrbitPosition(Body.OrbitRadius, Body.Eccentricity, Body.PeriapsisAngle, Body.Inclination, Body.OrbitAngle);
	}

	void ConfigureSky(UStaticMeshComponent& Sky, int32 SystemSeed, const FVector& SunDirection)
	{
		UMaterialInterface* Material = Sky.GetMaterial(0);
		float Intensity = 0.f;
		if (!Material || !Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Hole Intensity")), Intensity) || Intensity <= 0.f)
		{
			return;
		}
		UMaterialInstanceDynamic* Instance = Sky.CreateDynamicMaterialInstance(0);
		if (!Instance)
		{
			return;
		}

		FRandomStream Random(SystemSeed ^ 0x534B59);
		const float Side = Random.FRand() < 0.5f ? -1.f : 1.f;
		const double Azimuth = SunDirection.Rotation().Yaw + 180.0 + Random.FRandRange(-15.f, 15.f);
		const double Elevation = Random.FRandRange(15.f, 29.f);
		const FVector Direction = FRotator(Elevation, Azimuth, 0.0).Vector();
		Instance->SetVectorParameterValue(TEXT("Hole Direction"), FLinearColor(Direction.X, Direction.Y, Direction.Z));
		Instance->SetScalarParameterValue(TEXT("Horizon Sine"), Random.FRandRange(0.19f, 0.28f));
		Instance->SetScalarParameterValue(TEXT("Disk Tilt"), Side * Random.FRandRange(0.22f, 0.48f));
		Instance->SetScalarParameterValue(TEXT("Disk Inclination"), Random.FRandRange(0.14f, 0.29f));
		Instance->SetScalarParameterValue(TEXT("Disk Phase"), Random.FRand());
		Instance->SetScalarParameterValue(TEXT("Galaxy Longitude"), Random.FRandRange(0.f, 360.f));
		Instance->SetScalarParameterValue(TEXT("Galaxy Tilt"), -Side * Random.FRandRange(17.f, 42.f));
		Instance->SetScalarParameterValue(TEXT("Accent Longitude"), Azimuth + Side * 13.0);
		Instance->SetScalarParameterValue(TEXT("Accent Latitude"), Elevation);
		Instance->SetScalarParameterValue(TEXT("Accent Intensity"), Random.FRandRange(0.075f, 0.14f));
	}

	struct FOrbitBand
	{
		double Inner;
		double Outer;
	};

	double BodyRadius(const FNGSolarBody& Body, const FNGPlanetTerrain* Terrain = nullptr)
	{
		const double MeshRadius = Body.Mesh ? Body.Mesh->GetBounds().BoxExtent.GetMax() : 0.0;
		const double MeshRadiusScaled = MeshRadius * Body.MeshScale;
		if (!Terrain)
		{
			return MeshRadiusScaled;
		}
		const double FallbackRadius = Body.Mesh ? MeshRadiusScaled : 10000.0;
		const double TerrainRadius = Terrain->Radius > 0.0 ? Terrain->Radius : FallbackRadius;
		return FMath::Max(100.0, TerrainRadius);
	}

	double PlanetEnvelope(const FNGSolarPlanet& Planet, bool bHasDebris)
	{
		const double Radius = BodyRadius(Planet.Body, &Planet.Terrain);
		const FNGSolarBody& Body = Planet.Body;
		double Extent = Radius * (1.0 + FMath::Clamp(Planet.Terrain.Relief, 0.f, 0.08f));
		if (bHasDebris)
		{
			Extent = FMath::Max(Extent, Radius * 2.45);
		}
		if (Body.AtmosphereMaterial)
		{
			Extent = FMath::Max(Extent, Radius * Body.AtmosphereScaleMultiplier);
		}
		if (Body.CloudMaterial)
		{
			Extent = FMath::Max(Extent, Radius * Body.CloudScaleMultiplier);
		}
		if (Body.RingMesh)
		{
			const double MeshRadius = Body.Mesh ? Body.Mesh->GetBounds().BoxExtent.GetMax() : 0.0;
			const double RingRadius = Body.RingMesh->GetBounds().SphereRadius;
			const double VisualScale = MeshRadius > 0.0 ? Radius / MeshRadius : Body.MeshScale;
			Extent = FMath::Max(Extent, RingRadius * VisualScale * Body.RingScale);
		}
		return Extent;
	}

	FOrbitBand OrbitBand(const FNGSolarBody& Body, double Extent)
	{
		const double E = FMath::Clamp(Body.Eccentricity, 0.0, 0.65);
		return { FMath::Max(0.0, Body.OrbitRadius * (1.0 - E) - Extent), Body.OrbitRadius * (1.0 + E) + Extent };
	}

	double PlanetSystemEnvelope(const FNGSolarPlanet& Planet, bool bHasDebris)
	{
		double Envelope = PlanetEnvelope(Planet, bHasDebris);
		for (const FNGSolarBody& Moon : Planet.Moons)
		{
			Envelope = FMath::Max(Envelope, OrbitBand(Moon, BodyRadius(Moon)).Outer);
		}
		return Envelope;
	}

	void ArrangeMoonOrbits(FNGSolarPlanet& Planet, bool bHasDebris)
	{
		double InnerEdge = PlanetEnvelope(Planet, bHasDebris);
		for (FNGSolarBody& Moon : Planet.Moons)
		{
			const double Radius = BodyRadius(Moon);
			const double E = FMath::Clamp(Moon.Eccentricity, 0.0, 0.65);
			Moon.OrbitRadius = FMath::Max(Moon.OrbitRadius, (InnerEdge + 2.0 * Radius) / (1.0 - E));
			InnerEdge = OrbitBand(Moon, Radius).Outer;
		}
	}

	bool FitOrbit(FNGSolarBody& Body, double Extent, double Clearance, double OuterLimit, TArray<FOrbitBand>& Reserved)
	{
		Reserved.Sort([](const FOrbitBand& A, const FOrbitBand& B) { return A.Inner < B.Inner; });
		const double E = FMath::Clamp(Body.Eccentricity, 0.0, 0.65);
		double BestOrbit = 0.0;
		double Closest = TNumericLimits<double>::Max();
		auto ConsiderGap = [&](double Inner, double Outer)
		{
			const double MinAxis = (Inner + Extent + Clearance) / (1.0 - E);
			const double MaxAxis = (Outer - Extent - Clearance) / (1.0 + E);
			if (MinAxis <= MaxAxis)
			{
				const double Candidate = FMath::Clamp(Body.OrbitRadius, MinAxis, MaxAxis);
				const double Distance = FMath::Abs(Candidate - Body.OrbitRadius);
				if (Distance < Closest)
				{
					BestOrbit = Candidate;
					Closest = Distance;
				}
			}
		};

		double InnerEdge = 0.0;
		for (const FOrbitBand& Band : Reserved)
		{
			ConsiderGap(InnerEdge, FMath::Min(Band.Inner, OuterLimit));
			InnerEdge = FMath::Max(InnerEdge, Band.Outer);
		}
		ConsiderGap(InnerEdge, OuterLimit);
		if (BestOrbit <= 0.0)
		{
			return false;
		}
		Body.OrbitRadius = BestOrbit;
		Reserved.Add(OrbitBand(Body, Extent));
		return true;
	}

	enum class EPlanetDebrisShape : uint8
	{
		Arc,
		Clusters,
		Sparse,
		Count
	};
}

ANGSolarSystemGenerator::ANGSolarSystemGenerator()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SystemRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SystemRoot"));
	SetRootComponent(SystemRoot);

	SunLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SunLight"));
	SunLight->SetupAttachment(SystemRoot);
	SunLight->SetMobility(EComponentMobility::Movable);
	SunLight->SetIntensity(0.f);
	SunLight->SetAtmosphereSunLight(false);
	SunLight->SetForwardShadingPriority(1);

	OrbitalLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("OrbitalLight"));
	OrbitalLight->SetupAttachment(SystemRoot);
	OrbitalLight->SetMobility(EComponentMobility::Movable);
	OrbitalLight->SetIntensity(0.f);
	OrbitalLight->SetLightingChannels(false, true, false);
	OrbitalLight->SetCastShadows(false);
	OrbitalLight->SetUseInverseSquaredFalloff(false);
	OrbitalLight->SetLightFalloffExponent(2.f);

	OrbitalFillLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("OrbitalFillLight"));
	OrbitalFillLight->SetupAttachment(SystemRoot);
	OrbitalFillLight->SetMobility(EComponentMobility::Movable);
	OrbitalFillLight->SetIntensity(0.f);
	OrbitalFillLight->SetLightColor(FLinearColor(0.72f, 0.81f, 1.f));
	OrbitalFillLight->SetLightingChannels(false, true, false);
	OrbitalFillLight->SetCastShadows(false);
	OrbitalFillLight->SetAtmosphereSunLight(false);

	SkyFillLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyFillLight"));
	SkyFillLight->SetupAttachment(SystemRoot);
	SkyFillLight->SetMobility(EComponentMobility::Movable);
	SkyFillLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;
	SkyFillLight->bLowerHemisphereIsBlack = false;
	SkyFillLight->SetCastShadows(false);
	SkyFillLight->SetIntensity(0.f);

	SpacePostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("SpacePostProcess"));
	SpacePostProcess->SetupAttachment(SystemRoot);
	SpacePostProcess->bUnbound = true;
	SpacePostProcess->bEnabled = false;

	AsteroidPCG = CreateDefaultSubobject<UPCGComponent>(TEXT("AsteroidPCG"));
	AsteroidPCG->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateOnDemand;
}

void ANGSolarSystemGenerator::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

#if WITH_EDITOR
	if (!IsTemplate())
	{
		QueueEditorRefresh();
	}
#endif
}

#if WITH_EDITOR
void ANGSolarSystemGenerator::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsTemplate() && GetWorld() && GetWorld()->WorldType == EWorldType::Editor)
	{
		FCoreUObjectDelegates::OnObjectPropertyChanged.AddUObject(this, &ANGSolarSystemGenerator::OnDefinitionPropertyChanged);
		FCoreUObjectDelegates::OnObjectTransacted.AddUObject(this, &ANGSolarSystemGenerator::OnDefinitionTransacted);
		if (SystemDefinition)
		{
			QueueEditorRefresh();
		}
	}
}

void ANGSolarSystemGenerator::PostUnregisterAllComponents()
{
	FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
	FCoreUObjectDelegates::OnObjectTransacted.RemoveAll(this);
	CancelEditorRefresh();
	Super::PostUnregisterAllComponents();
}

void ANGSolarSystemGenerator::Destroyed()
{
	CancelEditorRefresh();
	const UWorld* World = GetWorld();
	if (World && World->WorldType == EWorldType::Editor && !World->bIsTearingDown)
	{
		ClearGeneratedSystem();
	}
	Super::Destroyed();
}

bool ANGSolarSystemGenerator::CanRefreshEditorPreview() const
{
	const UWorld* World = GetWorld();
	return bAutoRebuildInEditor && HasActorRegisteredAllComponents() && !IsActorBeingDestroyed()
		&& World && World->WorldType == EWorldType::Editor && !World->bIsTearingDown;
}

void ANGSolarSystemGenerator::OnDefinitionPropertyChanged(UObject* Object, FPropertyChangedEvent&)
{
	if (Object == SystemDefinition.Get())
	{
		QueueEditorRefresh();
	}
}

void ANGSolarSystemGenerator::OnDefinitionTransacted(UObject* Object, const FTransactionObjectEvent& Event)
{
	if (Object == SystemDefinition.Get() && Event.GetEventType() == ETransactionObjectEventType::UndoRedo)
	{
		QueueEditorRefresh();
	}
}

void ANGSolarSystemGenerator::QueueEditorRefresh()
{
	if (CanRefreshEditorPreview())
	{
		CancelEditorRefresh();
		PendingEditorRefresh = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ANGSolarSystemGenerator::RefreshEditorPreview), 0.18f);
	}
}

void ANGSolarSystemGenerator::CancelEditorRefresh()
{
	if (PendingEditorRefresh.IsValid())
	{
		FTSTicker::RemoveTicker(PendingEditorRefresh);
		PendingEditorRefresh.Reset();
	}
}

bool ANGSolarSystemGenerator::RefreshEditorPreview(float)
{
	if (!CanRefreshEditorPreview())
	{
		PendingEditorRefresh.Reset();
		return false;
	}
	if (AsteroidPCG && (AsteroidPCG->IsGenerating() || AsteroidPCG->IsCleaningUp()))
	{
		return true;
	}
	PendingEditorRefresh.Reset();
	RebuildSystem();
	return false;
}
#endif

void ANGSolarSystemGenerator::BeginPlay()
{
	Super::BeginPlay();
	FString SatelliteLevel;
	if (SystemDefinition && NGSolarMap::ReadSetting(TEXT("SatelliteLevel"), SatelliteLevel)
		&& UGameplayStatics::GetCurrentLevelName(this) == SatelliteLevel)
	{
		TActorIterator<ANGPlayableAsteroid> It(GetWorld());
		ANGPlayableAsteroid* Home = It ? *It : nullptr;
		if (Home) ++It;
		if (Home && !It)
		{
			for (int32 Variant = 1; Variant <= 2; ++Variant)
			{
				const FVector Offset = Variant == 1 ? FVector(410000, 90000, 0) : FVector(-460000, 160000, 0);
				const FTransform Pose(Home->GetActorLocation() + Offset);
				if (auto* Satellite = GetWorld()->SpawnActorDeferred<ANGPlayableAsteroid>(
					ANGPlayableAsteroid::StaticClass(), Pose, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
				{
					Satellite->ConfigureSatellite(*Home, Variant);
					Satellite->FinishSpawning(Pose);
				}
			}
		}
	}
	RebuildSystem();
}

void ANGSolarSystemGenerator::ClearGeneratedSystem()
{
	OrbitingBodies.Reset();

	for (const TWeakObjectPtr<ANGCelestialBody>& Body : SpawnedBodies)
	{
		if (ANGCelestialBody* SpawnedBody = Body.Get())
		{
			SpawnedBody->Destroy();
		}
	}
	SpawnedBodies.Reset();

	for (USceneComponent* Comp : GeneratedComponents)
	{
		if (Comp)
		{
			Comp->DestroyComponent();
		}
	}
	GeneratedComponents.Reset();

	if (AsteroidPCG)
	{
		AsteroidPCG->Cleanup(false);
	}
}

void ANGSolarSystemGenerator::RebuildSystem()
{
#if WITH_EDITOR
	CancelEditorRefresh();
#endif
	ClearGeneratedSystem();

	if (!SystemDefinition || !GetWorld())
	{
		OrbitalLight->SetIntensity(0.f);
		OrbitalFillLight->SetIntensity(0.f);
		SunLight->SetIntensity(0.f);
		SkyFillLight->SetIntensity(0.f);
		if (!SystemDefinition)
		{
			UE_LOG(LogNGSolarSystem, Warning, TEXT("%s has no Solar System Definition."), *GetName());
		}
		return;
	}

	const UNGSolarSystemDefinition& Definition = *SystemDefinition;
	const FVector SunRelativePosition = OrbitPosition(Definition.Sun);
	const bool bOrbitalLighting = Definition.UsesOrbitalLighting();
	OrbitalLight->SetRelativeLocation(SunRelativePosition);
	OrbitalLight->SetAttenuationRadius(Definition.OrbitalLightRadius * SystemRoot->GetComponentScale().GetAbsMax());
	OrbitalLight->SetLightColor(Definition.SunLightColor);
	OrbitalLight->SetIntensity(bOrbitalLighting ? Definition.SunLightIntensity : 0.f);
	OrbitalFillLight->SetRelativeRotation(Definition.OrbitalFillRotation);
	OrbitalFillLight->SetIntensity(bOrbitalLighting ? Definition.OrbitalFillIntensity : 0.f);

	SunLight->SetLightColor(Definition.SunLightColor);
	SunLight->SetIntensity(Definition.SunLightIntensity);
	SunLight->SetLightSourceAngle(Definition.SunLightSourceAngle);
	SunLight->ContactShadowLength = Definition.SunContactShadowLength;
	SunLight->MarkRenderStateDirty();
	if (Definition.bAutoAimSunLight)
	{
		const FTransform& RootTransform = SystemRoot->GetComponentTransform();
		const FVector PreferredTarget = RootTransform.TransformPosition(Definition.SunLightTarget);
		FVector Target = PreferredTarget;
		if (bOrbitalLighting)
		{
			double ClosestDistanceSq = TNumericLimits<double>::Max();
			for (TActorIterator<ANGPlayableAsteroid> It(GetWorld()); It; ++It)
			{
				const double DistanceSq = FVector::DistSquared(It->GetActorLocation(), PreferredTarget);
				if (DistanceSq < ClosestDistanceSq)
				{
					ClosestDistanceSq = DistanceSq;
					Target = It->GetActorLocation();
				}
			}
		}
		const FVector AimDirection = (Target - RootTransform.TransformPosition(SunRelativePosition)).GetSafeNormal();
		if (!AimDirection.IsNearlyZero())
		{
			SunLight->SetWorldRotation(AimDirection.Rotation());
		}
		else
		{
			SunLight->SetRelativeRotation(Definition.SunLightRotation);
		}
	}
	else
	{
		SunLight->SetRelativeRotation(Definition.SunLightRotation);
	}

	SkyFillLight->SetLightColor(Definition.SkyFillColor);
	SkyFillLight->SetIntensity(Definition.SkyFillIntensity);

	if (Definition.bOverridePostProcess)
	{
		SpacePostProcess->bEnabled = true;
		FPostProcessSettings& PP = SpacePostProcess->Settings;
		PP.bOverride_AutoExposureMethod = true;
		PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = Definition.ExposureCompensation;
		PP.bOverride_AutoExposureMinBrightness = true;
		PP.AutoExposureMinBrightness = Definition.MinEV100;
		PP.bOverride_AutoExposureMaxBrightness = true;
		PP.AutoExposureMaxBrightness = Definition.MaxEV100;
		PP.bOverride_BloomIntensity = true;
		PP.BloomIntensity = Definition.BloomIntensity;
		PP.bOverride_BloomThreshold = true;
		PP.BloomThreshold = Definition.BloomThreshold;
	}
	else
	{
		SpacePostProcess->bEnabled = false;
	}

	TArray<FVector4> AvoidSpheres;
	const bool bCanRender = GetNetMode() != NM_DedicatedServer;
	if (bCanRender)
	{
		if (UStaticMeshComponent* Sky = AddVisual(Definition.SkyMesh, Definition.SkyMaterial, SystemRoot, FVector::ZeroVector, Definition.SkyMeshScale, FRotator::ZeroRotator, false))
		{
			Sky->SetBoundsScale(4.f);
			ConfigureSky(*Sky, Definition.Seed, SystemRoot->GetComponentTransform().TransformVector(SunRelativePosition));
		}
		if (ANGCelestialBody* SunBody = SpawnBody(Definition.Sun, SunRelativePosition, TEXT("Sun"), Definition.Seed, nullptr, true))
		{
			const FVector WorldPos = SunBody->GetActorLocation();
			const double SafeRadius = FMath::Max(static_cast<double>(Definition.Sun.MeshScale) * 60.0, SunBody->GetSurfaceRadius() * 1.25);
			AvoidSpheres.Emplace(WorldPos.X, WorldPos.Y, WorldPos.Z, SafeRadius);
			if (Definition.SunGlareMaterial && Definition.SunGlareRadiusMultiplier > 0.f)
			{
				UMaterialBillboardComponent* Glare = NewObject<UMaterialBillboardComponent>(this);
				Glare->SetupAttachment(SystemRoot);
				Glare->SetRelativeLocation(SunRelativePosition);
				Glare->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Glare->SetCastShadow(false);
				const float GlareRadius = static_cast<float>(SafeRadius * Definition.SunGlareRadiusMultiplier);
				UMaterialInterface* GlareMaterial = Definition.SunGlareMaterial;
				static const FName DiskRadiusParameter(TEXT("DiskRadiusUV"));
				float ExistingDiskRadius = 0.f;
				if (GlareMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(DiskRadiusParameter), ExistingDiskRadius))
				{
					if (UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(GlareMaterial, Glare))
					{
						Instance->SetScalarParameterValue(DiskRadiusParameter, static_cast<float>(BodyRadius(Definition.Sun) / GlareRadius));
						GlareMaterial = Instance;
					}
				}
				Glare->AddElement(GlareMaterial, nullptr, false, GlareRadius, GlareRadius, nullptr);
				Glare->RegisterComponent();
				GeneratedComponents.Add(Glare);
			}
		}
	}

	TArray<FNGSolarPlanet> AllPlanets;
	BuildProceduralPlanets(Definition, AllPlanets);

	const float OrbitalSpeedScale = GetWorld()->IsGameWorld() ? Definition.ProceduralPlanets.OrbitalSpeedScale : 0.f;
	const double RefOrbitRadius = FMath::Max(1000.0, Definition.ProceduralPlanets.FirstOrbitRadius);

	TSet<FName> PlanetIds;
	for (int32 PlanetIndex = 0; PlanetIndex < AllPlanets.Num(); ++PlanetIndex)
	{
		const FNGSolarPlanet& Planet = AllPlanets[PlanetIndex];
		FName BodyId = Planet.PlanetId.IsNone() ? FName(*FString::Printf(TEXT("Planet_%d"), PlanetIndex + 1)) : Planet.PlanetId;
		if (PlanetIds.Contains(BodyId))
		{
			UE_LOG(LogNGSolarSystem, Warning, TEXT("Duplicate planet ID %s in %s."), *BodyId.ToString(), *GetName());
			continue;
		}
		PlanetIds.Add(BodyId);
		const uint32 BodyHash = HashCombine(FCrc::StrCrc32(*BodyId.ToString().ToLower()), GetTypeHash(Planet.TerrainSeedOffset));
		const int32 BodySeed = static_cast<int32>(HashCombine(GetTypeHash(Definition.Seed), BodyHash));
		const FVector PlanetPosition = OrbitPosition(Planet.Body);
		ANGCelestialBody* PlanetActor = SpawnBody(Planet.Body, PlanetPosition, BodyId, BodySeed, &Planet.Terrain);

		if (PlanetActor)
		{
			const FVector WorldPos = PlanetActor->GetActorLocation();
			const double SafeRadius = FMath::Max(static_cast<double>(Planet.Body.MeshScale) * 65.0, PlanetActor->GetSurfaceRadius() * 1.3);
			AvoidSpheres.Emplace(WorldPos.X, WorldPos.Y, WorldPos.Z, SafeRadius);

			GeneratePlanetAsteroids(Definition, *PlanetActor, PlanetPosition, PlanetIndex, bCanRender);

			if (OrbitalSpeedScale > 0.f && Planet.Body.OrbitRadius > UE_SMALL_NUMBER)
			{
				const double KeplerRate = OrbitalSpeedScale * FMath::Pow(RefOrbitRadius / Planet.Body.OrbitRadius, 1.5);
				OrbitingBodies.Add({ PlanetActor, nullptr, Planet.Body.OrbitRadius, Planet.Body.Eccentricity, Planet.Body.PeriapsisAngle, Planet.Body.Inclination, Planet.Body.OrbitAngle, KeplerRate });
			}
		}

		if (PlanetActor && !Planet.Moons.IsEmpty())
		{
			FNGPlanetTerrain MoonTerrain;
			MoonTerrain.SurfaceGravityScale = 0.35f;
			MoonTerrain.LongitudeSegments = 96;
			for (int32 MoonIndex = 0; MoonIndex < Planet.Moons.Num(); ++MoonIndex)
			{
				const FNGSolarBody& Moon = Planet.Moons[MoonIndex];
				const FName MoonId(*FString::Printf(TEXT("%s_Moon_%d"), *BodyId.ToString(), MoonIndex + 1));
				const FVector MoonPos = PlanetPosition + OrbitPosition(Moon);
				const int32 MoonSeed = static_cast<int32>(HashCombine(GetTypeHash(BodySeed), GetTypeHash(MoonIndex + 1)));
				if (ANGCelestialBody* MoonActor = SpawnBody(Moon, MoonPos, MoonId, MoonSeed, &MoonTerrain))
				{
					const FVector WorldPos = MoonActor->GetActorLocation();
					const double SafeRadius = FMath::Max(static_cast<double>(Moon.MeshScale) * 65.0, MoonActor->GetSurfaceRadius() * 1.25);
					AvoidSpheres.Emplace(WorldPos.X, WorldPos.Y, WorldPos.Z, SafeRadius);

					if (OrbitalSpeedScale > 0.f && Moon.OrbitRadius > UE_SMALL_NUMBER)
					{
						const double MoonKepler = OrbitalSpeedScale * 4.0 * FMath::Pow(RefOrbitRadius / FMath::Max(1000.0, Moon.OrbitRadius), 1.5);
						OrbitingBodies.Add({ MoonActor, PlanetActor, Moon.OrbitRadius, Moon.Eccentricity, Moon.PeriapsisAngle, Moon.Inclination, Moon.OrbitAngle, MoonKepler });
					}
				}
			}
		}
	}

	if (bCanRender)
	{
		GenerateDust(Definition);
		SkyFillLight->RecaptureSky();
	}
	GenerateAsteroids(Definition.AsteroidBelt, Definition.Seed, AvoidSpheres);
	SetActorTickEnabled(GetWorld()->IsGameWorld() && !OrbitingBodies.IsEmpty());
}

void ANGSolarSystemGenerator::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const FTransform& RootTransform = SystemRoot->GetComponentTransform();
	for (FNGOrbitingBody& Entry : OrbitingBodies)
	{
		ANGCelestialBody* BodyActor = Entry.Body.Get();
		if (!BodyActor)
		{
			continue;
		}
		Entry.CurrentAngle = FMath::Fmod(Entry.CurrentAngle + Entry.DegreesPerSecond * DeltaSeconds, 360.0);
		FVector RelativePos = OrbitPosition(Entry.OrbitRadius, Entry.Eccentricity, Entry.PeriapsisAngle, Entry.Inclination, Entry.CurrentAngle);
		if (ANGCelestialBody* ParentActor = Entry.ParentBody.Get())
		{
			RelativePos += RootTransform.InverseTransformPosition(ParentActor->GetActorLocation());
		}
		BodyActor->SetActorRelativeLocation(RelativePos);
	}
}

void ANGSolarSystemGenerator::BuildProceduralPlanets(const UNGSolarSystemDefinition& Definition, TArray<FNGSolarPlanet>& OutPlanets) const
{
	OutPlanets = Definition.Planets;

	const FNGProceduralPlanetsSettings& Proc = Definition.ProceduralPlanets;
	const bool bAddPlanets = Proc.bEnabled && Proc.PlanetMesh;
	if (!bAddPlanets && !Proc.bArrangeAuthoredOrbits)
	{
		return;
	}

	const bool bHasDebris = Definition.PlanetAsteroidCount > 0;
	const double Clearance = FMath::Max(0.0, Proc.MinOrbitClearance);
	const double SkyRadius = Definition.SkyMesh ? Definition.SkyMesh->GetBounds().BoxExtent.GetMin() * Definition.SkyMeshScale : 0.0;
	const double OuterLimit = SkyRadius > 0.0 ? SkyRadius * 0.92 : TNumericLimits<double>::Max();
	const FNGAsteroidBelt& Belt = Definition.AsteroidBelt;
	TArray<FOrbitBand> Reserved;
	const double SunDistance = OrbitPosition(Definition.Sun).Size();
	const double SunRadius = BodyRadius(Definition.Sun);
	Reserved.Add({ FMath::Max(0.0, SunDistance - SunRadius), SunDistance + SunRadius });
	if (Belt.Count > 0 && Belt.Meshes.ContainsByPredicate([](const FNGAsteroidMesh& Variant) { return Variant.Mesh && Variant.Weight > 0; }))
	{
		const double OuterRadius = FMath::Sqrt(FMath::Square(Belt.Radius + Belt.HalfWidth) + FMath::Square(Belt.HalfThickness));
		Reserved.Add({ FMath::Max(0.0, Belt.Radius - Belt.HalfWidth - Belt.MaxRockRadius()), OuterRadius + Belt.MaxRockRadius() });
	}

	FRandomStream LayoutRandom(static_cast<int32>(HashCombine(GetTypeHash(Definition.Seed), 0x0B17u)));
	bool bArrangedAuthoredOrbits = false;
	if (Proc.bArrangeAuthoredOrbits)
	{
		TArray<FNGSolarPlanet> ArrangedPlanets = OutPlanets;
		TArray<FOrbitBand> ArrangedBands = Reserved;
		TArray<int32> Order;
		Order.Reserve(ArrangedPlanets.Num());
		for (int32 Index = 0; Index < ArrangedPlanets.Num(); ++Index)
		{
			Order.Add(Index);
		}
		Order.StableSort([&ArrangedPlanets](int32 A, int32 B)
		{
			return ArrangedPlanets[A].Body.OrbitRadius < ArrangedPlanets[B].Body.OrbitRadius;
		});
		bArrangedAuthoredOrbits = true;
		for (int32 Index : Order)
		{
			FNGSolarPlanet& Planet = ArrangedPlanets[Index];
			Planet.Body.OrbitRadius *= LayoutRandom.FRandRange(1.0 - Proc.OrbitJitter, 1.0 + Proc.OrbitJitter);
			ArrangeMoonOrbits(Planet, bHasDebris);
			if (!FitOrbit(Planet.Body, PlanetSystemEnvelope(Planet, bHasDebris), Clearance, OuterLimit, ArrangedBands))
			{
				bArrangedAuthoredOrbits = false;
				UE_LOG(LogNGSolarSystem, Warning, TEXT("Authored orbits could not fit %s within the system. Keeping the authored layout."), *Planet.PlanetId.ToString());
				break;
			}
		}
		if (bArrangedAuthoredOrbits)
		{
			OutPlanets = MoveTemp(ArrangedPlanets);
			Reserved = MoveTemp(ArrangedBands);
		}
	}
	if (!bArrangedAuthoredOrbits)
	{
		for (const FNGSolarPlanet& Planet : OutPlanets)
		{
			Reserved.Add(OrbitBand(Planet.Body, PlanetSystemEnvelope(Planet, bHasDebris)));
		}
	}
	if (!bAddPlanets)
	{
		return;
	}

	FRandomStream Random(static_cast<int32>(HashCombine(GetTypeHash(Definition.Seed), 0x501A7u)));
	const int32 GroupSize = LayoutRandom.RandRange(2, 3);
	double PreferredOrbit = FMath::Max(1000.0, Proc.FirstOrbitRadius);
	TSet<FName> ExistingIds;
	for (const FNGSolarPlanet& Planet : OutPlanets)
	{
		ExistingIds.Add(Planet.PlanetId);
	}
	int32 NextId = 1;
	for (int32 Index = 0; Index < Proc.PlanetCount; ++Index)
	{
		if (Index > 0)
		{
			const double GroupSpacing = Index % GroupSize == 0 ? 1.35 : 0.85;
			const double Spacing = Proc.OrbitSpacingFactor * GroupSpacing * Random.FRandRange(1.f - Proc.OrbitJitter, 1.f + Proc.OrbitJitter);
			PreferredOrbit *= FMath::Max(1.06, Spacing);
		}

		const float ZoneT = Proc.PlanetCount > 1 ? static_cast<float>(Index) / static_cast<float>(Proc.PlanetCount - 1) : 0.5f;
		const TArray<TObjectPtr<UMaterialInterface>>* Palette = &Proc.HabitableZoneMaterials;
		if (ZoneT < 0.34f && !Proc.InnerZoneMaterials.IsEmpty())
		{
			Palette = &Proc.InnerZoneMaterials;
		}
		else if (ZoneT > 0.66f && !Proc.OuterZoneMaterials.IsEmpty())
		{
			Palette = &Proc.OuterZoneMaterials;
		}
		else if (Palette->IsEmpty())
		{
			Palette = !Proc.InnerZoneMaterials.IsEmpty() ? &Proc.InnerZoneMaterials : &Proc.OuterZoneMaterials;
		}

		FNGSolarPlanet Planet;
		do
		{
			Planet.PlanetId = FName(*FString::Printf(TEXT("ProcPlanet_%d"), NextId++));
		} while (ExistingIds.Contains(Planet.PlanetId));
		Planet.TerrainSeedOffset = Random.GetUnsignedInt();
		Planet.Terrain = Proc.Terrain;
		Planet.Body.Mesh = Proc.PlanetMesh;
		if (Palette && !Palette->IsEmpty())
		{
			Planet.Body.Material = (*Palette)[Random.RandHelper(Palette->Num())];
		}

		const float SizeBias = (ZoneT > 0.6f) ? Random.FRandRange(0.55f, 1.0f) : Random.FRandRange(0.0f, 0.7f);
		Planet.Body.MeshScale = FMath::Lerp(Proc.MinPlanetScale, Proc.MaxPlanetScale, SizeBias);
		Planet.Body.OrbitRadius = PreferredOrbit;
		Planet.Body.OrbitAngle = Random.FRandRange(0.0, 360.0);
		Planet.Body.Inclination = Random.FRandRange(-4.5, 4.5);
		Planet.Body.Eccentricity = Random.FRandRange(0.0, static_cast<double>(Proc.MaxEccentricity));
		Planet.Body.PeriapsisAngle = Random.FRandRange(0.0, 360.0);
		Planet.Body.AxialTilt = Random.FRandRange(-24.f, 24.f);
		Planet.Body.RotationSpeed = Random.FRandRange(0.8f, 3.2f);

		if (Proc.AtmosphereMaterial && ZoneT >= 0.25f)
		{
			Planet.Body.AtmosphereMaterial = Proc.AtmosphereMaterial;
		}
		if (Proc.CloudMaterial && ZoneT >= 0.3f && ZoneT <= 0.7f)
		{
			Planet.Body.CloudMaterial = Proc.CloudMaterial;
			Planet.Body.CloudRotationSpeed = Random.FRandRange(0.3f, 1.1f);
		}
		if (Proc.RingMesh && Proc.RingMaterial && ZoneT > 0.62f && Random.FRand() < 0.55f)
		{
			Planet.Body.RingMesh = Proc.RingMesh;
			Planet.Body.RingMaterial = Proc.RingMaterial;
			Planet.Body.RingScale = Random.FRandRange(2.0f, 2.8f);
			Planet.Body.RingTilt = FRotator(Random.FRandRange(-12.0, 12.0), 0.0, Random.FRandRange(-18.0, 18.0));
		}

		const int32 MoonCount = (ZoneT >= 0.3f && Proc.MaxMoonsPerPlanet > 0) ? Random.RandRange(0, Proc.MaxMoonsPerPlanet) : 0;
		for (int32 MoonIdx = 0; MoonIdx < MoonCount; ++MoonIdx)
		{
			FNGSolarBody Moon;
			Moon.Mesh = Proc.PlanetMesh;
			if (!Proc.MoonMaterials.IsEmpty())
			{
				Moon.Material = Proc.MoonMaterials[Random.RandHelper(Proc.MoonMaterials.Num())];
			}
			Moon.MeshScale = Planet.Body.MeshScale * Random.FRandRange(0.16f, 0.3f);
			Moon.OrbitRadius = Planet.Body.MeshScale * 65.0 * (2.6 + MoonIdx * 1.45);
			Moon.OrbitAngle = Random.FRandRange(0.0, 360.0);
			Moon.Inclination = Random.FRandRange(-8.0, 8.0);
			Moon.RotationSpeed = Random.FRandRange(1.0f, 4.0f);
			Planet.Moons.Add(MoveTemp(Moon));
		}

		ArrangeMoonOrbits(Planet, bHasDebris);
		if (FitOrbit(Planet.Body, PlanetSystemEnvelope(Planet, bHasDebris), Clearance, OuterLimit, Reserved))
		{
			PreferredOrbit = FMath::Max(PreferredOrbit, Planet.Body.OrbitRadius);
			OutPlanets.Add(MoveTemp(Planet));
		}
		else
		{
			UE_LOG(LogNGSolarSystem, Warning, TEXT("Could not fit procedural orbit for %s within the system."), *Planet.PlanetId.ToString());
		}
	}
}

void ANGSolarSystemGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		ClearGeneratedSystem();
	}
	else
	{
		SpawnedBodies.Reset();
		OrbitingBodies.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

UStaticMeshComponent* ANGSolarSystemGenerator::AddVisual(UStaticMesh* Mesh, UMaterialInterface* Material, USceneComponent* Parent, const FVector& Position, float Scale, const FRotator& Rotation, bool bCastShadow)
{
	if (!Mesh)
	{
		return nullptr;
	}

	UStaticMeshComponent* Visual = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Visual->SetupAttachment(Parent ? Parent : SystemRoot.Get());
	Visual->SetRelativeLocation(Position);
	Visual->SetRelativeRotation(Rotation);
	Visual->SetRelativeScale3D(FVector(Scale));
	Visual->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Visual->SetCastShadow(bCastShadow);
	Visual->SetBoundsScale(2.f);
	Visual->SetStaticMesh(Mesh);
	if (Material)
	{
		Visual->SetMaterial(0, Material);
	}
	Visual->RegisterComponent();
	GeneratedComponents.Add(Visual);
	return Visual;
}

ANGCelestialBody* ANGSolarSystemGenerator::SpawnBody(const FNGSolarBody& Body, const FVector& Position, FName BodyId, int32 BodySeed, const FNGPlanetTerrain* Terrain, bool bIsSun)
{
	if (!Terrain && !Body.Mesh)
	{
		return nullptr;
	}
	const FTransform RelativeTransform(Position);
	const FTransform WorldTransform = RelativeTransform * SystemRoot->GetComponentTransform();
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags = RF_Transient;
	SpawnParams.bAllowDuringConstructionScript = true;
	SpawnParams.bDeferConstruction = true;

	UClass* BodyClass = bIsSun ? ANGCelestialBody::StaticClass() : ANGPlayablePlanet::StaticClass();
	ANGCelestialBody* CelestialBody = GetWorld()->SpawnActor<ANGCelestialBody>(BodyClass, WorldTransform, SpawnParams);
	if (!CelestialBody)
	{
		UE_LOG(LogNGSolarSystem, Warning, TEXT("Could not spawn celestial body %s."), *BodyId.ToString());
		return nullptr;
	}
	CelestialBody->Configure(Body, Terrain, BodyId, BodySeed, OrbitalLight->GetComponentLocation(), !bIsSun && SystemDefinition->UsesOrbitalLighting(), bIsSun);
	CelestialBody->FinishSpawning(WorldTransform);
	if (GetWorld()->IsGameWorld())
	{
		CelestialBody->AttachToComponent(SystemRoot, FAttachmentTransformRules::KeepWorldTransform);
	}
	SpawnedBodies.Add(CelestialBody);
	return CelestialBody;
}

void ANGSolarSystemGenerator::GenerateAsteroids(const FNGAsteroidBelt& Belt, int32 SystemSeed, const TArray<FVector4>& AvoidSpheres)
{
	if (Belt.Count <= 0 || Belt.Meshes.IsEmpty())
	{
		return;
	}

	UPCGGraph* Graph = NewObject<UPCGGraph>(AsteroidPCG, NAME_None, RF_Transient);
	UNGPCGAsteroidPointsSettings* Points = nullptr;
	UPCGStaticMeshSpawnerSettings* Spawner = nullptr;
	UPCGNode* PointsNode = Graph->AddNodeOfType(Points);
	UPCGNode* SpawnerNode = Graph->AddNodeOfType(Spawner);
	if (!PointsNode || !SpawnerNode)
	{
		UE_LOG(LogNGSolarSystem, Error, TEXT("Failed to create asteroid PCG nodes for %s."), *GetName());
		return;
	}

	Points->BeltTransform = SystemRoot->GetComponentTransform();
	Points->Belt = Belt;
	Points->LayoutSeed = SystemSeed;
	Points->AvoidSpheres = AvoidSpheres;
	for (TActorIterator<ANGPlayableAsteroid> It(GetWorld()); It; ++It)
	{
		Points->AvoidSpheres.Emplace(It->GetActorLocation(), It->GetExclusionRadius());
	}

	Spawner->SetMeshSelectorType(UNGPCGAsteroidSelector::StaticClass());
	auto* AsteroidSelector = Cast<UNGPCGAsteroidSelector>(Spawner->MeshSelectorParameters);
	if (!AsteroidSelector)
	{
		UE_LOG(LogNGSolarSystem, Error, TEXT("Failed to configure asteroid mesh selection for %s."), *GetName());
		return;
	}

	auto* Selector = NewObject<UPCGMeshSelectorWeighted>(AsteroidSelector, NAME_None, RF_Transient);
	AsteroidSelector->WeightedSelector = Selector;
	for (const FNGAsteroidMesh& Variant : Belt.Meshes)
	{
		if (Variant.Mesh && Variant.Weight > 0 && Variant.Mesh->GetBounds().SphereRadius > UE_SMALL_NUMBER)
		{
			FPCGMeshSelectorWeightedEntry& Entry = Selector->MeshEntries.Emplace_GetRef(TSoftObjectPtr<UStaticMesh>(Variant.Mesh.Get()), Variant.Weight);
			if (SystemDefinition->UsesOrbitalLighting())
			{
				Entry.Descriptor.bCastShadow = false;
				Entry.Descriptor.LightingChannels.bChannel0 = false;
				Entry.Descriptor.LightingChannels.bChannel1 = true;
			}
			Entry.Descriptor.bUseDefaultCollision = false;
			Entry.Descriptor.BodyInstance.SetCollisionProfileName(Variant.bCollision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		}
	}
	if (Selector->MeshEntries.IsEmpty())
	{
		UE_LOG(LogNGSolarSystem, Warning, TEXT("%s has no asteroid meshes with positive weight."), *GetName());
		return;
	}

	using namespace PCGPinConstants;
	if (!Graph->AddEdge(PointsNode, DefaultOutputLabel, SpawnerNode, DefaultInputLabel) ||
		!Graph->AddEdge(SpawnerNode, DefaultOutputLabel, Graph->GetOutputNode(), DefaultOutputLabel))
	{
		UE_LOG(LogNGSolarSystem, Error, TEXT("Failed to connect asteroid PCG nodes for %s."), *GetName());
		return;
	}

	AsteroidPCG->Seed = SystemSeed;
	AsteroidPCG->SetGraphLocal(Graph);
	if (!AsteroidPCG->IsGenerating() && AsteroidPCG->GenerateLocalGetTaskId(true) == InvalidPCGTaskId)
	{
		UE_LOG(LogNGSolarSystem, Warning, TEXT("Asteroid generation could not be scheduled for %s."), *GetName());
	}
}

void ANGSolarSystemGenerator::GenerateDust(const UNGSolarSystemDefinition& Definition)
{
	if (Definition.DustEffect)
	{
		if (UNiagaraComponent* NiagaraComp = UNiagaraFunctionLibrary::SpawnSystemAttached(Definition.DustEffect, SystemRoot, NAME_None,
			Definition.DustCenter, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, false))
		{
			NiagaraComp->SetFlags(RF_Transient);
			GeneratedComponents.Add(NiagaraComp);
		}
		return;
	}

	if (!Definition.DustMesh || Definition.DustCount <= 0)
	{
		return;
	}

	FRandomStream Random(static_cast<int32>(HashCombine(GetTypeHash(Definition.Seed), 0xD057u)));
	const FNGAsteroidBeltLayout BeltLayout(Definition.AsteroidBelt, Definition.Seed);
	TArray<FTransform> Transforms;
	Transforms.Reserve(Definition.DustCount);
	const float MinScale = Definition.DustMinScale;
	const float MaxScale = FMath::Max(MinScale, Definition.DustMaxScale);
	const double BeltOuter = Definition.AsteroidBelt.Radius + Definition.AsteroidBelt.HalfWidth;

	for (int32 Index = 0; Index < Definition.DustCount; ++Index)
	{
		FVector Position;
		if (Definition.bDustFollowsBelt && BeltOuter > 0.0)
		{
			Position = BeltLayout.Sample(Random);
		}
		else
		{
			const double X = Random.FRand() - Random.FRand();
			const double Y = Random.FRand() - Random.FRand();
			const double Z = Random.FRand() - Random.FRand();
			Position = Definition.DustCenter + Definition.DustExtent * FVector(X, Y, Z);
		}

		const FQuat Rotation = FRotator(Random.FRandRange(0.0, 360.0), Random.FRandRange(0.0, 360.0), Random.FRandRange(0.0, 360.0)).Quaternion();
		const FVector Scale(
			Random.FRandRange(MinScale, MaxScale),
			Random.FRandRange(MinScale, MaxScale),
			Random.FRandRange(MinScale, MaxScale));
		Transforms.Emplace(Rotation, Position, Scale);
	}
	UInstancedStaticMeshComponent* Dust = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Dust->SetupAttachment(SystemRoot);
	Dust->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Dust->SetStaticMesh(Definition.DustMesh);
	Dust->SetCastShadow(false);
	Dust->SetBoundsScale(3.f);
	if (Definition.DustMaterial)
	{
		Dust->SetMaterial(0, Definition.DustMaterial);
	}
	Dust->RegisterComponent();
	Dust->AddInstances(Transforms, false, false, false);
	GeneratedComponents.Add(Dust);
}

void ANGSolarSystemGenerator::GeneratePlanetAsteroids(const UNGSolarSystemDefinition& Definition, ANGCelestialBody& Planet, const FVector& PlanetPosition, int32 PlanetIndex, bool bCanRender)
{
	const double PlanetRadius = Planet.GetSurfaceRadius();
	if (Definition.PlanetAsteroidCount <= 0 || PlanetRadius <= UE_SMALL_NUMBER)
	{
		return;
	}

	struct FAsteroidBatch
	{
		const FNGAsteroidMesh* Variant;
		FBoxSphereBounds Bounds;
		double CumulativeWeight;
		TArray<FTransform> Transforms;
	};

	TArray<FAsteroidBatch> Batches;
	double TotalWeight = 0.0;
	bool bHasCollisionVariants = false;
	for (const FNGAsteroidMesh& Variant : Definition.AsteroidBelt.Meshes)
	{
		if (!Variant.Mesh || Variant.Weight <= 0)
		{
			continue;
		}
		const FBoxSphereBounds Bounds = Variant.Mesh->GetBounds();
		if (Bounds.SphereRadius > UE_SMALL_NUMBER)
		{
			TotalWeight += Variant.Weight;
			Batches.Add({ &Variant, Bounds, TotalWeight, {} });
			bHasCollisionVariants |= Variant.bCollision;
		}
	}
	if (Batches.IsEmpty() || (!bCanRender && !bHasCollisionVariants))
	{
		return;
	}

	FRandomStream Random(static_cast<int32>(HashCombine(GetTypeHash(Planet.GetSeed()), 0xA57E201Du)));
	const uint32 ShapeIndex = (GetTypeHash(Definition.Seed) + static_cast<uint32>(PlanetIndex)) % static_cast<uint32>(EPlanetDebrisShape::Count);
	const EPlanetDebrisShape Shape = static_cast<EPlanetDebrisShape>(ShapeIndex);
	const FVector Outward = PlanetPosition.GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
	const FVector Tangent = FVector::CrossProduct(FVector::UpVector, Outward).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector)
		.RotateAngleAxis(Random.FRandRange(-28.0, 28.0), Outward);
	const FVector ArcNormal = FVector::CrossProduct(Outward, Tangent);
	const double ArcCenter = Random.FRandRange(-0.9, 0.9);
	const FVector SecondCluster = Random.VRand();
	const int32 Count = Shape == EPlanetDebrisShape::Sparse ? FMath::Max(1, Definition.PlanetAsteroidCount / 8) : Definition.PlanetAsteroidCount;
	TArray<FVector4> PlacedAsteroids;
	PlacedAsteroids.Reserve(Count);

	for (int64 Attempt = 0; PlacedAsteroids.Num() < Count && Attempt < static_cast<int64>(Count) * 4; ++Attempt)
	{
		FVector Direction;
		double Distance;
		switch (Shape)
		{
		case EPlanetDebrisShape::Arc:
		{
			const double Angle = ArcCenter + Random.FRandRange(-1.35, 1.35);
			const double HeightBias = Random.FRandRange(-0.08, 0.08);
			Direction = (Outward * FMath::Cos(Angle) + Tangent * FMath::Sin(Angle) + ArcNormal * HeightBias).GetSafeNormal();
			Distance = PlanetRadius * Random.FRandRange(1.45, 2.36);
			break;
		}
		case EPlanetDebrisShape::Clusters:
		{
			const FVector Axis = Random.FRand() < 0.65f ? Outward : SecondCluster;
			Direction = Random.VRandCone(Axis, 0.72f);
			Distance = PlanetRadius * Random.FRandRange(1.42, 2.40);
			break;
		}
		default:
			Direction = Random.VRand();
			Distance = PlanetRadius * Random.FRandRange(1.65, 2.40);
			break;
		}

		const FVector Position = Direction * Distance;
		const double SizeBias = FMath::Pow(Random.FRand(), 3.f);
		const double AsteroidRadius = PlanetRadius * FMath::Lerp(0.0008, 0.021, SizeBias);
		const bool bOverlaps = PlacedAsteroids.ContainsByPredicate([&](const FVector4& Other)
		{
			const FVector OtherPosition(Other.X, Other.Y, Other.Z);
			return FVector::DistSquared(Position, OtherPosition) < FMath::Square(AsteroidRadius + Other.W);
		});
		if (bOverlaps)
		{
			continue;
		}
		PlacedAsteroids.Emplace(Position.X, Position.Y, Position.Z, AsteroidRadius);

		const double Draw = Random.FRand() * TotalWeight;
		FAsteroidBatch* Batch = &Batches.Last();
		for (FAsteroidBatch& Candidate : Batches)
		{
			if (Draw < Candidate.CumulativeWeight)
			{
				Batch = &Candidate;
				break;
			}
		}

		const double Pitch = Random.FRandRange(0.0, 360.0);
		const double Yaw = Random.FRandRange(0.0, 360.0);
		const double Roll = Random.FRandRange(0.0, 360.0);
		if (bCanRender || Batch->Variant->bCollision)
		{
			FTransform& Transform = Batch->Transforms.Emplace_GetRef(FRotator(Pitch, Yaw, Roll), Position, FVector(AsteroidRadius / Batch->Bounds.SphereRadius));
			Transform.AddToTranslation(-Transform.TransformVector(Batch->Bounds.Origin));
		}
	}

	for (const FAsteroidBatch& Batch : Batches)
	{
		if (Batch.Transforms.IsEmpty())
		{
			continue;
		}
		UInstancedStaticMeshComponent* Asteroids = NewObject<UInstancedStaticMeshComponent>(&Planet, NAME_None, RF_Transient);
		Asteroids->SetupAttachment(Planet.GetRootComponent());
		if (Definition.UsesOrbitalLighting())
		{
			Asteroids->SetCastShadow(false);
			Asteroids->SetLightingChannels(false, true, false);
		}
		Asteroids->SetStaticMesh(Batch.Variant->Mesh);
		Asteroids->SetCollisionProfileName(Batch.Variant->bCollision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		Asteroids->SetCanEverAffectNavigation(false);
		Asteroids->RegisterComponent();
		Asteroids->AddInstances(Batch.Transforms, false, false, false);
	}
}
