#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#if WITH_EDITOR
#include "Containers/Ticker.h"
#endif
#include "NGSolarSystemGenerator.generated.h"

class ANGCelestialBody;
class UDirectionalLightComponent;
class UPointLightComponent;
class UPCGComponent;
class UPostProcessComponent;
class USceneComponent;
class USkyLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UNGSolarSystemDefinition;

struct FNGAsteroidBelt;
struct FNGPlanetTerrain;
struct FNGSolarBody;
struct FNGSolarPlanet;
#if WITH_EDITOR
struct FPropertyChangedEvent;
class FTransactionObjectEvent;
#endif

UCLASS(meta=(PrioritizeCategories="SolarSystem"))
class NEXTGENONE_API ANGSolarSystemGenerator : public AActor
{
	GENERATED_BODY()

public:
	ANGSolarSystemGenerator();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(CallInEditor, Category="SolarSystem")
	void RebuildSystem();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
#if WITH_EDITOR
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
	virtual void Destroyed() override;
#endif

private:
	struct FNGOrbitingBody
	{
		TWeakObjectPtr<ANGCelestialBody> Body;
		TWeakObjectPtr<ANGCelestialBody> ParentBody;
		double OrbitRadius = 0.0;
		double Eccentricity = 0.0;
		double PeriapsisAngle = 0.0;
		double Inclination = 0.0;
		double CurrentAngle = 0.0;
		double DegreesPerSecond = 0.0;
	};

	void ClearGeneratedSystem();
	void BuildProceduralPlanets(const UNGSolarSystemDefinition& Definition, TArray<FNGSolarPlanet>& OutPlanets) const;
	UStaticMeshComponent* AddVisual(UStaticMesh* Mesh, UMaterialInterface* Material, USceneComponent* Parent, const FVector& Position, float Scale, const FRotator& Rotation = FRotator::ZeroRotator, bool bCastShadow = true);
	ANGCelestialBody* SpawnBody(const FNGSolarBody& Body, const FVector& Position, FName BodyId, int32 BodySeed, const FNGPlanetTerrain* Terrain = nullptr, bool bIsSun = false);
	void GenerateAsteroids(const FNGAsteroidBelt& Belt, int32 SystemSeed, const TArray<FVector4>& AvoidSpheres);
	void GenerateDust(const UNGSolarSystemDefinition& Definition);
	void GeneratePlanetAsteroids(const UNGSolarSystemDefinition& Definition, ANGCelestialBody& Planet, const FVector& PlanetPosition, int32 PlanetIndex, bool bCanRender);

#if WITH_EDITOR
	bool CanRefreshEditorPreview() const;
	void OnDefinitionPropertyChanged(UObject* Object, FPropertyChangedEvent&);
	void OnDefinitionTransacted(UObject* Object, const FTransactionObjectEvent& Event);
	void QueueEditorRefresh();
	void CancelEditorRefresh();
	bool RefreshEditorPreview(float);

	FTSTicker::FDelegateHandle PendingEditorRefresh;
#endif

	UPROPERTY(EditAnywhere, Category="SolarSystem") TObjectPtr<UNGSolarSystemDefinition> SystemDefinition;
	UPROPERTY(EditAnywhere, Category="SolarSystem") bool bAutoRebuildInEditor = true;

	UPROPERTY(VisibleAnywhere, Category="SolarSystem") TObjectPtr<USceneComponent> SystemRoot;
	UPROPERTY(VisibleAnywhere, Category="SolarSystem") TObjectPtr<UDirectionalLightComponent> SunLight;
	UPROPERTY(VisibleAnywhere, Category="SolarSystem") TObjectPtr<UPointLightComponent> OrbitalLight;
	UPROPERTY(VisibleAnywhere, Category="SolarSystem") TObjectPtr<UDirectionalLightComponent> OrbitalFillLight;
	UPROPERTY(VisibleAnywhere, Category="SolarSystem") TObjectPtr<USkyLightComponent> SkyFillLight;
	UPROPERTY(VisibleAnywhere, Category="SolarSystem") TObjectPtr<UPostProcessComponent> SpacePostProcess;
	UPROPERTY(VisibleAnywhere, Category="SolarSystem") TObjectPtr<UPCGComponent> AsteroidPCG;

	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> GeneratedComponents;
	TArray<TWeakObjectPtr<ANGCelestialBody>> SpawnedBodies;
	TArray<FNGOrbitingBody> OrbitingBodies;
};
