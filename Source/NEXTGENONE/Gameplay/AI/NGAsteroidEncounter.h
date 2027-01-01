#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/TimerHandle.h"
#include "NGAsteroidEncounter.generated.h"

class ANGBotCharacter;
class APawn;
class UNGPlanetNavComponent;

UCLASS(Blueprintable, PrioritizeCategories = ("Encounter", "Encounter|Companions", "Encounter|Gang"))
class NEXTGENONE_API ANGAsteroidEncounter : public AActor
{
	GENERATED_BODY()

public:
	ANGAsteroidEncounter();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter", meta = (DisplayPriority = "1"))
	bool bAutoSpawnOnPlayerReady = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Companions", meta = (DisplayPriority = "1"))
	TSubclassOf<ANGBotCharacter> CompanionBotClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Companions", meta = (DisplayPriority = "2", ClampMin = "0", ClampMax = "16"))
	int32 CompanionCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Companions", meta = (DisplayPriority = "3"))
	FName CompanionTeamName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Companions", meta = (DisplayPriority = "4", ClampMin = "150.0", Units = "cm"))
	float CompanionSpawnRadius = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Companions", meta = (DisplayPriority = "5", ClampMin = "150.0", Units = "cm"))
	float CompanionEscortDistance = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Companions", meta = (DisplayPriority = "6", ClampMin = "400.0", Units = "cm"))
	float CompanionLeashDistance = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Gang", meta = (DisplayPriority = "1"))
	TSubclassOf<ANGBotCharacter> GangBotClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Gang", meta = (DisplayPriority = "2", ClampMin = "0", ClampMax = "24"))
	int32 GangCount = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Gang", meta = (DisplayPriority = "3"))
	FName GangTeamName = TEXT("Raiders");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Gang", meta = (DisplayPriority = "4"))
	bool bUseFixedGangLocation = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Gang", meta = (DisplayPriority = "5", ClampMin = "400.0", Units = "cm", EditCondition = "!bUseFixedGangLocation"))
	float GangEncounterDistance = 2600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Gang", meta = (DisplayPriority = "6", ClampMin = "150.0", Units = "cm"))
	float GangSpreadRadius = 550.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter|Gang", meta = (DisplayPriority = "7", ClampMin = "0.0", Units = "cm"))
	float GangPatrolRadius = 700.f;

	UFUNCTION(BlueprintCallable, Category = "Encounter")
	bool SpawnEncounterForPawn(APawn* PlayerPawn);

	bool HasSpawned() const { return bEncounterSpawned; }
	const TArray<TWeakObjectPtr<ANGBotCharacter>>& GetSpawnedCompanions() const { return SpawnedCompanions; }
	const TArray<TWeakObjectPtr<ANGBotCharacter>>& GetSpawnedGang() const { return SpawnedGang; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
	void TryAutoSpawn();
	APawn* FindReadyPlayerPawn() const;
	FName ResolveCompanionTeam(const APawn& PlayerPawn) const;
	bool ComputeSurfaceTransform(const FVector& SurfacePoint, const FVector& FacingDirection,
		const UNGPlanetNavComponent* PlanetNav, const ANGBotCharacter& Template, FTransform& OutTransform) const;
	ANGBotCharacter* SpawnBotAt(TSubclassOf<ANGBotCharacter> BotClass, const FTransform& Transform,
		FName TeamName, bool bEscort, APawn* Leader, float EscortAngleDeg, const FVector& PatrolAnchor);

	FTimerHandle RetryTimer;
	TArray<TWeakObjectPtr<ANGBotCharacter>> SpawnedCompanions;
	TArray<TWeakObjectPtr<ANGBotCharacter>> SpawnedGang;
	bool bEncounterSpawned = false;
};
