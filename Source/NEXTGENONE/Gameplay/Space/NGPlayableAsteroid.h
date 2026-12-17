#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NGPlayableAsteroid.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UNGRadialGravityComponent;
struct FNGPlayableAsteroidMesh;

UCLASS(Config=Game, meta=(PrioritizeCategories="Asteroid"))
class NEXTGENONE_API ANGPlayableAsteroid : public AActor
{
	GENERATED_BODY()

public:
	ANGPlayableAsteroid();

	UFUNCTION(CallInEditor, Category="Asteroid")
	void Rebuild();

	double GetExclusionRadius() const;

protected:
	virtual void PreRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
#if WITH_EDITOR
	virtual void PostRegisterAllComponents() override;
#endif

private:
	void ConfigureGravity();
	void BuildMesh(bool bForce = false);
	void BuildOutcrops(const FNGPlayableAsteroidMesh& Surface);

	UPROPERTY(Config)
	TArray<TSoftObjectPtr<UStaticMesh>> CliffMeshes;

	UPROPERTY(Config)
	TArray<TSoftObjectPtr<UStaticMesh>> RockMeshes;

	UPROPERTY(Config)
	TArray<TSoftObjectPtr<UStaticMesh>> MineralMeshes;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Outcrops;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="1"))
	int32 Seed = 72819;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="2", ClampMin="1.0", Units="cm"))
	FVector Radii = FVector(30000.0, 25000.0, 20000.0);

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="3", ClampMin="8", ClampMax="256", UIMin="8", UIMax="256"))
	int32 Resolution = 128;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="4", ClampMin="0.0", ClampMax="0.2", UIMin="0.0", UIMax="0.2"))
	float Relief = 0.06f;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="5", ClampMin="0", ClampMax="32", UIMin="0", UIMax="32"))
	int32 CraterCount = 8;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="6"))
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="7", ClampMin="0.0", Units="cm"))
	double ExclusionPadding = 5000.0;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="8", ClampMin="0", ClampMax="2"))
	float SurfaceGravityScale = 0.35f;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="9", ClampMin="100", Units="cm"))
	double GravityFalloffDistance = 4000.0;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="10", ClampMin="0", ClampMax="1"))
	float TerrainBlend = 1.f;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="11", ClampMin="0.0", ClampMax="2400.0", UIMin="0.0", UIMax="2400.0", Units="cm"))
	double RoadWidth = 1000.0;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="12", ClampMin="0.0", ClampMax="3500.0", UIMin="0.0", UIMax="3500.0", Units="cm"))
	double BuildingPadRadius = 1800.0;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="13", ClampMin="0", ClampMax="300"))
	int32 ClusterCount = 72;

	UPROPERTY(VisibleAnywhere, Category="Asteroid")
	TObjectPtr<UProceduralMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category="Asteroid")
	TObjectPtr<UNGRadialGravityComponent> GravitySource;

	int32 LastSeed = 0;
	FVector LastRadii = FVector::ZeroVector;
	int32 LastResolution = 0;
	float LastRelief = 0.0f;
	int32 LastCraterCount = 0;
	float LastTerrainBlend = -1.f;
	double LastRoadWidth = -1.0;
	double LastBuildingPadRadius = -1.0;
	int32 LastClusterCount = -1;
	FVector LastScale = FVector::ZeroVector;
};
