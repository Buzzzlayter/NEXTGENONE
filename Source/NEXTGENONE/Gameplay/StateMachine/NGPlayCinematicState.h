#pragma once

#include "HFSMState.h"
#include "TimerManager.h"
#include "NGPlayCinematicState.generated.h"

class AActor;
class APlayerController;
class APawn;
class ACineCameraActor;
class ALevelSequenceActor;
class ULevelSequence;
class ULevelSequencePlayer;
class ULocalPlayer;
class UNGCharacterStateMachineComponent;

UCLASS(Blueprintable, DisplayName="Play Cinematic")
class NEXTGENONE_API UNGPlayCinematicState : public UHFSMState
{
	GENERATED_BODY()

public:
	virtual TArray<FName> GetDeclaredTransitionEvents() const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic", meta=(ExposeOnSpawn="true"))
	TObjectPtr<ULevelSequence> Sequence;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic", meta=(ExposeOnSpawn="true"))
	FName CameraBindingTag = TEXT("CinematicCamera");

	UFUNCTION(BlueprintCallable, Category="Cinematic")
	void Skip();

protected:
	virtual void Enter() override;
	virtual void Exit(FName Event) override;

private:
	UFUNCTION() void HandleFinished();
	UFUNCTION() void HandleStopped();
	UFUNCTION() void HandlePawnChanged(APawn* OldPawn, APawn* NewPawn);

	void RequestResult(FName Event);
	void CancelForAvatarChange();
	void ReleasePlayback();
	void ResetRun();

	UPROPERTY(Transient) TObjectPtr<ULevelSequencePlayer> SequencePlayer;
	UPROPERTY(Transient) TObjectPtr<ALevelSequenceActor> SequenceActor;
	UPROPERTY(Transient) TObjectPtr<ACineCameraActor> CinematicCamera;
	TWeakObjectPtr<APlayerController> PlaybackController;
	TWeakObjectPtr<ULocalPlayer> PlaybackLocalPlayer;
	TWeakObjectPtr<APawn> PlaybackPawn;
	TWeakObjectPtr<AActor> PreviousViewTarget;
	TWeakObjectPtr<UWorld> PlaybackWorld;
	TWeakObjectPtr<UNGCharacterStateMachineComponent> CharacterState;
	FDelegateHandle CharacterStateHandle;
	FTimerHandle CompletionTimer;
	FTimerHandle PlaybackTimeout;

	uint64 RunSerial = 0;
	FName PendingResult;
	bool bRunning = false;
	bool bAvatarInvalidated = false;
	bool bStoppedPending = false;
};
