#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "NGSolarSystemDefinition.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class UStaticMesh;

USTRUCT(BlueprintType)
struct FNGSolarBody
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Body") TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere, Category="Body") TObjectPtr<UMaterialInterface> Material;
	UPROPERTY(EditAnywhere, Category="Body", meta=(ClampMin="0.01", ToolTip="Scale of mesh bodies. For a terrain planet this sets the radius only when Terrain Radius is zero.")) float MeshScale = 1.f;
	UPROPERTY(EditAnywhere, Category="Orbit", meta=(ClampMin="0", Units="cm")) double OrbitRadius = 0.0;
	UPROPERTY(EditAnywhere, Category="Orbit", meta=(Units="deg")) double OrbitAngle = 0.0;
	UPROPERTY(EditAnywhere, Category="Orbit", meta=(Units="deg")) double Inclination = 0.0;
	UPROPERTY(EditAnywhere, Category="Orbit", meta=(ClampMin="0.0", ClampMax="0.65")) double Eccentricity = 0.0;
	UPROPERTY(EditAnywhere, Category="Orbit", meta=(Units="deg")) double PeriapsisAngle = 0.0;
	UPROPERTY(EditAnywhere, Category="Orbit", meta=(Units="deg")) float AxialTilt = 0.f;
	UPROPERTY(EditAnywhere, Category="Orbit", meta=(Units="deg/s")) float RotationSpeed = 0.f;

	UPROPERTY(EditAnywhere, Category="Atmosphere") TObjectPtr<UMaterialInterface> AtmosphereMaterial;
	UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(EditCondition="Mesh != nullptr && AtmosphereMaterial != nullptr", EditConditionHides, ClampMin="1.001")) float AtmosphereScaleMultiplier = 1.035f;
	UPROPERTY(EditAnywhere, Category="Atmosphere") TObjectPtr<UMaterialInterface> CloudMaterial;
	UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(EditCondition="Mesh != nullptr && CloudMaterial != nullptr", EditConditionHides, ClampMin="1.001")) float CloudScaleMultiplier = 1.015f;
	UPROPERTY(EditAnywhere, Category="Atmosphere", meta=(EditCondition="Mesh != nullptr && CloudMaterial != nullptr", EditConditionHides, Units="deg/s")) float CloudRotationSpeed = 0.6f;

	UPROPERTY(EditAnywhere, Category="Rings") TObjectPtr<UStaticMesh> RingMesh;
	UPROPERTY(EditAnywhere, Category="Rings") TObjectPtr<UMaterialInterface> RingMaterial;
	UPROPERTY(EditAnywhere, Category="Rings", meta=(EditCondition="RingMesh != nullptr", EditConditionHides, ClampMin="0.01")) float RingScale = 2.4f;
	UPROPERTY(EditAnywhere, Category="Rings", meta=(EditCondition="RingMesh != nullptr", EditConditionHides)) FRotator RingTilt = FRotator(12.0, 0.0, 18.0);
};

USTRUCT(BlueprintType)
struct FNGPlanetTerrain
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category="Terrain", meta=(ClampMin="0", Units="cm")) double Radius = 0.0;
	UPROPERTY(EditAnywhere, Category="Terrain", meta=(ClampMin="0", ClampMax="0.08")) float Relief = 0.018f;
	UPROPERTY(EditAnywhere, Category="Terrain", meta=(ClampMin="0", ClampMax="16")) int32 ImpactCraterCount = 8;
	UPROPERTY(EditAnywhere, Category="Terrain", meta=(ClampMin="32", ClampMax="256")) int32 LongitudeSegments = 128;
	UPROPERTY(EditAnywhere, Category="Gravity", meta=(ClampMin="0", ClampMax="2")) float SurfaceGravityScale = 1.f;
	UPROPERTY(EditAnywhere, Category="Gravity", meta=(ClampMin="100", Units="cm")) double GravityFalloffDistance = 4000.0;
};

USTRUCT(BlueprintType)
struct FNGSolarPlanet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Planet") FName PlanetId;
	UPROPERTY(EditAnywhere, Category="Planet") int32 TerrainSeedOffset = 0;
	UPROPERTY(EditAnywhere, Category="Planet") FNGPlanetTerrain Terrain;
	UPROPERTY(EditAnywhere, Category="Planet") FNGSolarBody Body;
	UPROPERTY(EditAnywhere, Category="Planet") TArray<FNGSolarBody> Moons;
};

USTRUCT(BlueprintType)
struct FNGAsteroidMesh
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Asteroid") TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(ClampMin="1")) int32 Weight = 1;
	UPROPERTY(EditAnywhere, Category="Asteroid") bool bCollision = false;
};

USTRUCT(BlueprintType)
struct FNGAsteroidBelt
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Belt") TArray<FNGAsteroidMesh> Meshes;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0")) int32 Count = 780;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="1", Units="cm")) double Radius = 95000.0;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0", Units="cm")) double HalfWidth = 14000.0;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0", Units="cm")) double HalfThickness = 8500.0;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0.01", ToolTip="Minimum scale relative to a 2 m bounding radius, before axis variation.")) float MinMeshScale = 2.f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0.01", ToolTip="Maximum scale relative to a 2 m bounding radius, before axis variation.")) float MaxMeshScale = 34.f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0.5")) float ScaleExponent = 5.5f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0.0", ClampMax="0.5")) float NonUniformScaleVariance = 0.22f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(DisplayName="Density Frequency", ClampMin="1", ClampMax="24")) int32 ClusterCount = 7;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(DisplayName="Density Contrast", ClampMin="0.0", ClampMax="1.0")) float ClusterProbability = 0.6f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0")) int32 GapCount = 2;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(EditCondition="GapCount > 0", EditConditionHides, ClampMin="0.0", ClampMax="0.3")) float GapWidthRatio = 0.08f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(ClampMin="0.0", ClampMax="2.0")) float SpiralTwist = 0.45f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(EditCondition="Count > 0", EditConditionHides, ClampMin="0.0")) float LargeAsteroidScaleThreshold = 21.f;
	UPROPERTY(EditAnywhere, Category="Belt", meta=(EditCondition="Count > 0", EditConditionHides, ClampMin="0", ClampMax="20")) int32 SubClusterDebrisCount = 3;

	static constexpr double ReferenceRadius = 200.0;

	double MaxRockRadius() const
	{
		return ReferenceRadius * FMath::Max(MinMeshScale, MaxMeshScale) * (1.0 + FMath::Clamp(NonUniformScaleVariance, 0.f, 0.5f));
	}
};

USTRUCT(BlueprintType)
struct FNGProceduralPlanetsSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Procedural", meta=(DisplayName="Generate Additional Planets")) bool bEnabled = false;
	UPROPERTY(EditAnywhere, Category="Procedural") bool bArrangeAuthoredOrbits = false;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bArrangeAuthoredOrbits || (bEnabled && PlanetMesh != nullptr)", EditConditionHides, ClampMin="0", Units="cm")) double MinOrbitClearance = 15000.0;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides, ClampMin="1", ClampMax="20")) int32 PlanetCount = 5;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides, ClampMin="1000", Units="cm")) double FirstOrbitRadius = 32000.0;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides, ClampMin="1.15", ClampMax="2.5")) double OrbitSpacingFactor = 1.65;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bArrangeAuthoredOrbits || (bEnabled && PlanetMesh != nullptr)", EditConditionHides, ClampMin="0.0", ClampMax="0.35")) float OrbitJitter = 0.12f;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides, ClampMin="0.0", ClampMax="0.5")) float MaxEccentricity = 0.12f;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(DisplayName="Orbit Speed (Play Only)", ClampMin="0.0")) float OrbitalSpeedScale = 0.f;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides, ClampMin="1.0")) float MinPlanetScale = 12.f;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides, ClampMin="1.0")) float MaxPlanetScale = 48.f;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides, ClampMin="0", ClampMax="5")) int32 MaxMoonsPerPlanet = 2;
	UPROPERTY(EditAnywhere, Category="Procedural", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides)) FNGPlanetTerrain Terrain;

	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled", EditConditionHides)) TObjectPtr<UStaticMesh> PlanetMesh;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides)) TObjectPtr<UStaticMesh> RingMesh;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides)) TObjectPtr<UMaterialInterface> AtmosphereMaterial;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides)) TObjectPtr<UMaterialInterface> CloudMaterial;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr && RingMesh != nullptr", EditConditionHides)) TObjectPtr<UMaterialInterface> RingMaterial;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides)) TArray<TObjectPtr<UMaterialInterface>> InnerZoneMaterials;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides)) TArray<TObjectPtr<UMaterialInterface>> HabitableZoneMaterials;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr", EditConditionHides)) TArray<TObjectPtr<UMaterialInterface>> OuterZoneMaterials;
	UPROPERTY(EditAnywhere, Category="Procedural|Assets", meta=(EditCondition="bEnabled && PlanetMesh != nullptr && MaxMoonsPerPlanet > 0", EditConditionHides)) TArray<TObjectPtr<UMaterialInterface>> MoonMaterials;
};

UCLASS(BlueprintType, meta=(PrioritizeCategories="System Sun Planets Procedural Asteroids Sky Dust"))
class NEXTGENONE_API UNGSolarSystemDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="System") int32 Seed = 72819;
	UPROPERTY(EditAnywhere, Category="System") bool bOverridePostProcess = true;
	UPROPERTY(EditAnywhere, Category="System", meta=(EditConditionHides, EditCondition="bOverridePostProcess")) float ExposureCompensation = 0.f;
	UPROPERTY(EditAnywhere, Category="System", meta=(EditConditionHides, EditCondition="bOverridePostProcess")) float MinEV100 = -1.f;
	UPROPERTY(EditAnywhere, Category="System", meta=(EditConditionHides, EditCondition="bOverridePostProcess")) float MaxEV100 = 2.5f;
	UPROPERTY(EditAnywhere, Category="System", meta=(EditConditionHides, EditCondition="bOverridePostProcess", ClampMin="0")) float BloomIntensity = 0.85f;
	UPROPERTY(EditAnywhere, Category="System", meta=(EditConditionHides, EditCondition="bOverridePostProcess")) float BloomThreshold = 1.2f;

	UPROPERTY(EditAnywhere, Category="Sun") FNGSolarBody Sun;
	UPROPERTY(EditAnywhere, Category="Sun") TObjectPtr<UMaterialInterface> SunGlareMaterial;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(EditCondition="SunGlareMaterial != nullptr", EditConditionHides, ClampMin="0")) float SunGlareRadiusMultiplier = 4.5f;
	UPROPERTY(EditAnywhere, Category="Sun") FLinearColor SunLightColor = FLinearColor(1.f, 0.83f, 0.65f);
	UPROPERTY(EditAnywhere, Category="Sun", meta=(ClampMin="0")) float SunLightIntensity = 12.f;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(ClampMin="0")) float SunLightSourceAngle = 1.5f;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(ClampMin="0", ClampMax="0.1", ToolTip="Screen-space contact shadow length of the sun, as a fraction of the screen. Grounds rocks, buildings and characters on the asteroid surface where shadow maps lose detail. 0 disables.")) float SunContactShadowLength = 0.02f;
	UPROPERTY(EditAnywhere, Category="Sun") bool bAutoAimSunLight = true;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(EditCondition="bAutoAimSunLight")) bool bUseOrbitalLighting = true;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(EditCondition="bAutoAimSunLight && bUseOrbitalLighting", ClampMin="1", Units="cm")) float OrbitalLightRadius = 4500000.f;
	bool UsesOrbitalLighting() const { return bAutoAimSunLight && bUseOrbitalLighting; }
	UPROPERTY(EditAnywhere, Category="Sun", meta=(EditConditionHides, EditCondition="bAutoAimSunLight")) FVector SunLightTarget = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(EditConditionHides, EditCondition="!bAutoAimSunLight")) FRotator SunLightRotation = FRotator(-12.0, -8.0, 0.0);
	UPROPERTY(EditAnywhere, Category="Sun") FLinearColor SkyFillColor = FLinearColor(0.08f, 0.12f, 0.22f);
	UPROPERTY(EditAnywhere, Category="Sun", meta=(ClampMin="0")) float SkyFillIntensity = 0.06f;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(EditCondition="bAutoAimSunLight && bUseOrbitalLighting", ClampMin="0", Units="lx")) float OrbitalFillIntensity = 0.30f;
	UPROPERTY(EditAnywhere, Category="Sun", meta=(EditCondition="bAutoAimSunLight && bUseOrbitalLighting")) FRotator OrbitalFillRotation = FRotator(38.f, 119.f, 0.f);
	UPROPERTY(EditAnywhere, Category="Planets") TArray<FNGSolarPlanet> Planets;
	UPROPERTY(EditAnywhere, Category="Procedural") FNGProceduralPlanetsSettings ProceduralPlanets;
	UPROPERTY(EditAnywhere, Category="Asteroids") FNGAsteroidBelt AsteroidBelt;
	UPROPERTY(EditAnywhere, Category="Asteroids", meta=(ClampMin="0")) int32 PlanetAsteroidCount = 80;

	UPROPERTY(EditAnywhere, Category="Sky") TObjectPtr<UStaticMesh> SkyMesh;
	UPROPERTY(EditAnywhere, Category="Sky", meta=(EditCondition="SkyMesh != nullptr", EditConditionHides)) TObjectPtr<UMaterialInterface> SkyMaterial;
	UPROPERTY(EditAnywhere, Category="Sky", meta=(EditCondition="SkyMesh != nullptr", EditConditionHides, ClampMin="1")) float SkyMeshScale = 9000.f;

	UPROPERTY(EditAnywhere, Category="Dust") TObjectPtr<UNiagaraSystem> DustEffect;
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect == nullptr", EditConditionHides)) TObjectPtr<UStaticMesh> DustMesh;
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect == nullptr && DustMesh != nullptr", EditConditionHides)) TObjectPtr<UMaterialInterface> DustMaterial;
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect != nullptr || (DustMesh != nullptr && DustCount > 0 && !bDustFollowsBelt)", EditConditionHides)) FVector DustCenter = FVector(117000.0, 0.0, 0.0);
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect == nullptr && DustMesh != nullptr && DustCount > 0 && !bDustFollowsBelt", EditConditionHides, Units="cm")) FVector DustExtent = FVector(26000.0, 11000.0, 7000.0);
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect == nullptr && DustMesh != nullptr", EditConditionHides, ClampMin="0")) int32 DustCount = 2200;
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect == nullptr && DustMesh != nullptr && DustCount > 0", EditConditionHides, ClampMin="0.001")) float DustMinScale = 0.02f;
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect == nullptr && DustMesh != nullptr && DustCount > 0", EditConditionHides, ClampMin="0.001")) float DustMaxScale = 0.09f;
	UPROPERTY(EditAnywhere, Category="Dust", meta=(EditCondition="DustEffect == nullptr && DustMesh != nullptr && DustCount > 0", EditConditionHides)) bool bDustFollowsBelt = false;
};
