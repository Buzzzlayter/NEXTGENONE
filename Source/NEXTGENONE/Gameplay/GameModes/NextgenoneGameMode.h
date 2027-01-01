#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/TimerHandle.h"
#include "Gameplay/GameModes/NGPlayerStart.h"
#include "NextgenoneGameMode.generated.h"

class APlayerController;

/** One gameplay configuration shared by the game and its combat test mode. */
UCLASS()
class NEXTGENONE_API ANextgenoneGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ANextgenoneGameMode();
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndPlay(EEndPlayReason::Type Reason) override;
	UPROPERTY(EditDefaultsOnly, Category="NEXTGENONE|Respawn", meta=(ClampMin="0.1")) float RespawnDelay = 3.f;
	UPROPERTY(EditDefaultsOnly, Category="NEXTGENONE|Respawn", meta=(ClampMin="1")) float CorpseLifetime = 15.f;
	UPROPERTY(EditDefaultsOnly, Category="NEXTGENONE|Team") FName DefaultPlayerTeamName = TEXT("Players");
	FName GetDefaultPlayerTeamName() const { return DefaultPlayerTeamName; }

protected:
	UPROPERTY(EditDefaultsOnly, Category="NEXTGENONE|Respawn")
	FNGSpawnPlacement DefaultPlacement;

	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;
	virtual void InitStartSpot_Implementation(AActor* StartSpot, AController* NewPlayer) override;

private:
	void ScheduleRespawn(APawn* DeadPawn);
	void ClearRespawn(AController* Controller);
	TMap<TWeakObjectPtr<APlayerController>, FTimerHandle> RespawnTimers;
};
