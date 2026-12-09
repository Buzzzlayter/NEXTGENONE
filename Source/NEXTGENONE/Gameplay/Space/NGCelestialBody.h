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
	void Configure(const FNGSolarBody& Appearance, const FNGPlanetTerrain* Terrain, FName BodyId, int32 BodySeed);
	FName GetPlanetId() const { return PlanetId; }
	int32 GetSeed() const { return Seed; }
	double GetSurfaceRadius() const { return SurfaceRadius; }
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void BuildBodyVisuals();
	void GenerateSurface();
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
};
