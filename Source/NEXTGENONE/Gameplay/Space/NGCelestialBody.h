#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/Space/NGSolarSystemDefinition.h"
#include "NGCelestialBody.generated.h"

class UProceduralMeshComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS(meta=(PrioritizeCategories="Planet"))
class NEXTGENONE_API ANGCelestialBody : public AActor
{
	GENERATED_BODY()

public:
	ANGCelestialBody();
	void Configure(const FNGSolarBody& Appearance, const FNGPlanetTerrain* Terrain, FName BodyId, int32 BodySeed, const FVector& InSunPositionWS, bool bInUseOrbitalLighting = false, bool bInIsSun = false);
	FName GetPlanetId() const { return PlanetId; }
	int32 GetSeed() const { return Seed; }
	double GetSurfaceRadius() const { return SurfaceRadius; }
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void GenerateSurface();
	const FNGPlanetTerrain& GetTerrainDefinition() const { return TerrainDefinition; }

private:
	void BuildBodyVisuals();
	UStaticMeshComponent* AddVisual(UStaticMesh* Mesh, UMaterialInterface* Material, float Scale, const FRotator& Rotation = FRotator::ZeroRotator);

	UPROPERTY(EditAnywhere, Category="Planet") FName PlanetId = TEXT("Planet");
	UPROPERTY(EditAnywhere, Category="Planet") int32 Seed = 72819;
	UPROPERTY(EditAnywhere, Category="Planet") bool bGenerateTerrain = true;
	UPROPERTY(EditAnywhere, Category="Planet") FNGPlanetTerrain TerrainDefinition;
	UPROPERTY(EditAnywhere, Category="Planet") FNGSolarBody AppearanceDefinition;

	UPROPERTY() TObjectPtr<USceneComponent> BodyRoot;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> TerrainMesh;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> SurfaceVisual;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Clouds;
	double SurfaceRadius = 0.0;
	FVector SunPositionWS = FVector::ZeroVector;
	bool bUseOrbitalLighting = false;
	bool bIsSun = false;
};

UCLASS(NotPlaceable, meta=(PrioritizeCategories="Planet"))
class NEXTGENONE_API ANGPlayablePlanet final : public ANGCelestialBody
{
	GENERATED_BODY()

protected:
	virtual void GenerateSurface() override;
};
