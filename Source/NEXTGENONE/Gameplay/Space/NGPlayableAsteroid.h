#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NGPlayableAsteroid.generated.h"

class UProceduralMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UInstancedStaticMeshComponent;
class UNGPlayableAsteroidGeology;
class UNGPlanetNavComponent;
class UNGRadialGravityComponent;
class UNGInventoryItemDefinition;
class UStaticMesh;
class ANGInventoryBox;
struct FNGPlayableAsteroidMesh;

USTRUCT(BlueprintType)
struct NEXTGENONE_API FNGPlayableAsteroidResourceDeposit
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Asteroid|Resources")
	FText DepositTitle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Asteroid|Resources")
	TSubclassOf<UNGInventoryItemDefinition> ItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Asteroid|Resources")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Asteroid|Resources", meta=(ClampMin="1", ClampMax="200"))
	int32 NodeCount = 12;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Asteroid|Resources", meta=(ClampMin="1", ClampMax="99"))
	int32 MinAmount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Asteroid|Resources", meta=(ClampMin="1", ClampMax="99"))
	int32 MaxAmount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Asteroid|Resources", meta=(ClampMin="0.1", ClampMax="5.0"))
	float MeshScale = 1.f;
};

USTRUCT(BlueprintType)
struct NEXTGENONE_API FNGPlayableAsteroidSurfaceSample
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Asteroid|Surface")
	float RoadMask = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Asteroid|Surface")
	float RutMask = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Asteroid|Surface")
	float BermMask = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Asteroid|Surface")
	float PadMask = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Asteroid|Surface")
	float RegolithSoftness = 0.5f;

	UPROPERTY(BlueprintReadOnly, Category="Asteroid|Surface")
	float TractionScale = 1.f;
};

UCLASS(meta=(PrioritizeCategories="Asteroid"))
class NEXTGENONE_API ANGPlayableAsteroid : public AActor
{
	GENERATED_BODY()

public:
	ANGPlayableAsteroid();

#if WITH_EDITOR
	UFUNCTION(CallInEditor, Category="Asteroid", meta=(ToolTip="Return to procedural preview. Removes generated baked components from this actor, keeping the asset on disk."))
	void Preview();

	UFUNCTION(CallInEditor, Category="Asteroid", meta=(ToolTip="Bake a new Nanite mesh and generated rock instances. Save the level to keep the new assignment."))
	void Bake();
#endif

	double GetExclusionRadius() const;
	void ConfigureSatellite(const ANGPlayableAsteroid& Home, int32 Variant);
	UNGPlanetNavComponent* GetPlanetNav() const { return PlanetNav; }

	UFUNCTION(BlueprintPure, Category="Asteroid|Surface")
	FNGPlayableAsteroidSurfaceSample SampleSurfaceAt(const FVector& WorldLocation, const FVector& SurfaceNormal) const;

protected:
	virtual void PreRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
#if WITH_EDITOR
	virtual void PostRegisterAllComponents() override;
#endif

private:
	void ConfigureGravity();
	void BuildMesh(bool bForce = false);
	void RebuildPlanetNav();
	void GenerateSurface(FNGPlayableAsteroidMesh& Surface, int32 SurfaceResolution) const;
	void BuildOutcrops(const FNGPlayableAsteroidMesh& Surface, bool bBake);
	void SpawnResourceDeposits();
	void DestroyResourceDeposits();
#if WITH_EDITOR
	void RemoveBakedComponents();
#endif

#if WITH_EDITORONLY_DATA
	UPROPERTY(EditAnywhere, Category="Asteroid|Bake", meta=(ClampMin="8", ClampMax="1024"))
	int32 NaniteResolution = 1024;

	UPROPERTY(EditAnywhere, Category="Asteroid|Bake", meta=(ClampMin="8", ClampMax="256"))
	int32 CollisionResolution = 256;
#endif

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BakedSurface;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> BakedOutcrops;

	UPROPERTY(EditAnywhere, Category="Asteroid", meta=(DisplayPriority="14"))
	TObjectPtr<UNGPlayableAsteroidGeology> Geology;

	UPROPERTY(EditAnywhere, Category="Asteroid|Resources", meta=(DisplayPriority="15"))
	TArray<FNGPlayableAsteroidResourceDeposit> ResourceDeposits;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TWeakObjectPtr<ANGInventoryBox>> SpawnedResourceNodes;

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

	UPROPERTY(VisibleAnywhere, Category="Asteroid|Navigation")
	TObjectPtr<UNGPlanetNavComponent> PlanetNav;

	int32 LastSeed = 0;
	FVector LastRadii = FVector::ZeroVector;
	int32 LastResolution = 0;
	float LastRelief = 0.0f;
	int32 LastCraterCount = 0;
	float LastTerrainBlend = -1.f;
	double LastRoadWidth = -1.0;
	double LastBuildingPadRadius = -1.0;
	int32 LastClusterCount = -1;
	TWeakObjectPtr<UNGPlayableAsteroidGeology> LastGeology;
	FVector LastScale = FVector::ZeroVector;
};
