#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "NGPlanetNavComponent.generated.h"

class UInstancedStaticMeshComponent;
struct FNGPlayableAsteroidMesh;

USTRUCT()
struct FNGPlanetNavCell
{
	GENERATED_BODY()

	FVector WorldPosition = FVector::ZeroVector;
	FVector WorldNormal = FVector::UpVector;
	float SlopePenalty = 0.f;
	uint8 bTerrainWalkable = 0;
	uint16 ObstacleCount = 0;

	bool IsWalkable() const { return bTerrainWalkable != 0 && ObstacleCount == 0; }
};

UCLASS(ClassGroup=(Navigation), meta=(BlueprintSpawnableComponent))
class NEXTGENONE_API UNGPlanetNavComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UNGPlanetNavComponent();

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="16", ClampMax="128"))
	int32 GridResolution = 48;

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="15.0", ClampMax="75.0"))
	float MaxWalkableSlopeDegrees = 48.f;

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="50.0"))
	float MinObstacleRadius = 150.f;

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0.0"))
	float AgentPaddingRadius = 60.f;

	void BuildFromSurface(const FNGPlayableAsteroidMesh& Surface, const FVector& InRadii, float InRelief, double InInfluencePadding,
		const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& BlockingOutcrops);
	void BuildFromParameters(const FVector& InRadii, int32 Seed, float InRelief, int32 CraterCount, double InInfluencePadding);
	bool IsBuilt() const { return Cells.Num() > 0 && Resolution > 0; }
	bool ContainsPosition(const FVector& WorldPosition) const;
	FVector GetPlanetCenter() const;
	double GetMaxInfluenceRadius() const { return MaxInfluenceRadius; }

	bool ProjectPoint(const FVector& WorldPosition, FVector& OutSurfacePoint, FVector& OutNormal, int32 MaxSearchRings = 3) const;
	bool IsLocationWalkable(const FVector& WorldPosition) const;
	bool FindPath(const FVector& StartWorld, const FVector& GoalWorld, TArray<FVector>& OutWaypoints, int32 MaxExpansions = 2048) const;
	bool HasRoute(const FVector& StartWorld, const FVector& GoalWorld, int32 MaxExpansions = 1024) const;
	bool FindRandomReachablePoint(const FVector& OriginWorld, float MinRadius, float MaxRadius, FVector& OutPoint, int32 MaxAttempts = 16) const;
	void FindTacticalPoints(const FVector& OriginWorld, const FVector& TargetWorld, bool bHasTarget,
		float MinTargetDist, float MaxTargetDist, int32 MaxResults, TArray<TPair<FVector, float>>& OutScoredPoints) const;
	void MarkObstacleSphere(const FVector& WorldCenter, float Radius, bool bBlocked);
	void DrawDebugAround(const FVector& FocusWorld, float ViewRadius = 12000.f) const;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	int32 DirectionToCell(const FVector& CubeDirection) const;
	int32 WorldToCell(const FVector& WorldPosition) const;
	int32 FindNearestWalkableCell(int32 StartCell, int32 MaxRings) const;
	int32 GetNeighbors(int32 CellIndex, int32 OutNeighbors[8]) const;
	bool IsSegmentWalkable(int32 CellA, int32 CellB) const;

	TArray<FNGPlanetNavCell> Cells;
	int32 Resolution = 0;
	FVector Radii = FVector(1.0);
	double MaxInfluenceRadius = 0.0;

	mutable TArray<uint32> VisitStamp;
	mutable TArray<float> GScore;
	mutable TArray<float> FScore;
	mutable TArray<int32> CameFrom;
	mutable TArray<uint8> ClosedFlag;
	mutable uint32 SearchSerial = 0;
};

UCLASS()
class NEXTGENONE_API UNGPlanetNavSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterNav(UNGPlanetNavComponent* Nav);
	void UnregisterNav(UNGPlanetNavComponent* Nav);
	UNGPlanetNavComponent* FindNavForLocation(const FVector& WorldPosition) const;

	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return true; }
	virtual void Tick(float DeltaTime) override;

private:
	TArray<TWeakObjectPtr<UNGPlanetNavComponent>> NavComponents;
};
