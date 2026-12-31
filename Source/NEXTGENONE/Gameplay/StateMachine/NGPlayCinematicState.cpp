#include "Gameplay/StateMachine/NGPlayCinematicState.h"

#include "CineCameraActor.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieSceneSequencePlaybackSettings.h"
#include "Misc/QualifiedFrameTime.h"

namespace
{
	const FName FinishedEvent(TEXT("Finished"));
	const FName SkippedEvent(TEXT("Skipped"));
	const FName FailedEvent(TEXT("Failed"));
}

TArray<FName> UNGPlayCinematicState::GetDeclaredTransitionEvents() const
{
	return {FinishedEvent, SkippedEvent, FailedEvent};
}

void UNGPlayCinematicState::Enter()
{
	ResetRun();
	Super::Enter();

	bRunning = true;
	PlaybackWorld = GetWorld();
	UWorld* World = PlaybackWorld.Get();
	APlayerController* PC = GetPlayerController();
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (!IsValid(World) || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer
		|| !IsValid(PC) || !PC->IsLocalController() || PC->GetWorld() != World
		|| !IsValid(LocalPlayer) || PC->GetLocalPlayer() != LocalPlayer
		|| !GameInstance || GameInstance->GetLocalPlayers().Num() != 1
		|| !IsValid(Sequence) || CameraBindingTag.IsNone())
	{
		RequestResult(FailedEvent);
		return;
	}

	APawn* Pawn = PC->GetPawn();
	auto* Machine = IsValid(Pawn) ? Pawn->FindComponentByClass<UNGCharacterStateMachineComponent>() : nullptr;
	if (!IsValid(Machine) || !Machine->IsGameplayReady(TAG_NGAlive))
	{
		RequestResult(FailedEvent);
		return;
	}

	PlaybackController = PC;
	PlaybackLocalPlayer = LocalPlayer;
	PlaybackPawn = Pawn;
	PreviousViewTarget = PC->GetViewTarget();
	CharacterState = Machine;
	PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnChanged);
	CharacterStateHandle = Machine->OnStateChanged.AddWeakLambda(this, [this](FGameplayTag, FGameplayTag)
	{
		const auto* Current = CharacterState.Get();
		if (!IsValid(Current) || !Current->HasStateTag(TAG_NGAlive)) CancelForAvatarChange();
	});

	ALevelSequenceActor* Actor = nullptr;
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bAutoPlay = false;
	Settings.bDisableCameraCuts = true;
	Settings.bDisableLookAtInput = false;
	Settings.bDisableMovementInput = false;
	Settings.bHideHud = false;
	Settings.bHidePlayer = false;
	Settings.bPauseAtEnd = false;
	Settings.bRandomStartTime = false;
	Settings.PlayRate = 1.f;
	SequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(PC, Sequence, Settings, Actor);
	SequenceActor = Actor;
	if (IsValid(SequenceActor))
	{
		SequenceActor->SetReplicatePlayback(false);
		SequenceActor->SetReplicates(false);
	}
	if (!IsValid(SequencePlayer) || !IsValid(SequenceActor)
		|| SequenceActor->FindNamedBindings(CameraBindingTag).Num() != 1
		|| SequencePlayer->GetFrameDuration() <= 0)
	{
		RequestResult(FailedEvent);
		return;
	}

	FVector Location;
	FRotator Rotation;
	PC->GetPlayerViewPoint(Location, Rotation);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags |= RF_Transient;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CinematicCamera = World->SpawnActor<ACineCameraActor>(Location, Rotation, SpawnParameters);
	if (!IsValid(CinematicCamera))
	{
		RequestResult(FailedEvent);
		return;
	}
	CinematicCamera->SetReplicates(false);
	CinematicCamera->SetActorEnableCollision(false);
	SequenceActor->SetBindingByTag(CameraBindingTag, {CinematicCamera.Get()}, false);
	SequencePlayer->SetIgnorePlaybackReplication(true);
	SequencePlayer->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleFinished);
	SequencePlayer->OnStop.AddUniqueDynamic(this, &ThisClass::HandleStopped);

	const float DurationSeconds = static_cast<float>(SequencePlayer->GetDuration().AsSeconds());
	if (!FMath::IsFinite(DurationSeconds) || DurationSeconds <= 0.f)
	{
		RequestResult(FailedEvent);
		return;
	}
	const uint64 StartedRun = RunSerial;
	World->GetTimerManager().SetTimer(PlaybackTimeout, FTimerDelegate::CreateWeakLambda(this, [this, StartedRun]()
	{
		if (bRunning && RunSerial == StartedRun)
		{
			bStoppedPending = false;
			RequestResult(FailedEvent);
		}
	}), DurationSeconds + 5.f, false);
	PC->SetViewTarget(CinematicCamera);
	SequencePlayer->Play();
}

void UNGPlayCinematicState::Skip()
{
	if (bRunning && IsValid(SequencePlayer)) RequestResult(SkippedEvent);
}

void UNGPlayCinematicState::HandleFinished()
{
	RequestResult(FinishedEvent);
}

void UNGPlayCinematicState::HandleStopped()
{
	if (bRunning && PendingResult.IsNone()) bStoppedPending = true;
	RequestResult(FailedEvent);
}

void UNGPlayCinematicState::HandlePawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (NewPawn != PlaybackPawn.Get()) CancelForAvatarChange();
}

void UNGPlayCinematicState::CancelForAvatarChange()
{
	if (!bRunning) return;
	bAvatarInvalidated = true;
	RequestResult(FailedEvent);
}

void UNGPlayCinematicState::RequestResult(FName Event)
{
	if (!bRunning || Event.IsNone()) return;
	if (!PendingResult.IsNone())
	{
		if (bAvatarInvalidated) PendingResult = FailedEvent;
		else if (Event == FinishedEvent && PendingResult == FailedEvent && bStoppedPending) PendingResult = FinishedEvent;
		return;
	}
	PendingResult = Event;
	const uint64 CompletedRun = RunSerial;
	UWorld* World = PlaybackWorld.Get();
	if (!IsValid(World) || World->bIsTearingDown)
	{
		bRunning = false;
		ReleasePlayback();
		TriggerTransitionEvent(Event);
		return;
	}
	CompletionTimer = World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, CompletedRun]()
	{
		if (RunSerial != CompletedRun || !bRunning || !GetParentFSM() || GetParentFSM()->GetActiveState() != this) return;
		FName Result = PendingResult;
		if (Result != FailedEvent)
		{
			const auto* PC = PlaybackController.Get();
			const auto* Machine = CharacterState.Get();
			if (!IsValid(PC) || PC->GetWorld() != PlaybackWorld.Get()
				|| PC->GetLocalPlayer() != PlaybackLocalPlayer.Get() || !PlaybackLocalPlayer.IsValid()
				|| PC->GetPawn() != PlaybackPawn.Get() || !PlaybackPawn.IsValid()
				|| !IsValid(Machine) || !Machine->IsGameplayReady(TAG_NGAlive))
			{
				Result = FailedEvent;
				bAvatarInvalidated = true;
			}
		}
		bRunning = false;
		ReleasePlayback();
		TriggerTransitionEvent(Result);
	}));
}

void UNGPlayCinematicState::ReleasePlayback()
{
	if (auto* Machine = CharacterState.Get()) Machine->OnStateChanged.Remove(CharacterStateHandle);
	CharacterStateHandle.Reset();
	CharacterState.Reset();
	APlayerController* PC = PlaybackController.Get();
	if (IsValid(PC)) PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePawnChanged);
	if (IsValid(SequencePlayer))
	{
		SequencePlayer->OnFinished.RemoveDynamic(this, &ThisClass::HandleFinished);
		SequencePlayer->OnStop.RemoveDynamic(this, &ThisClass::HandleStopped);
	}
	UWorld* World = PlaybackWorld.Get();
	if (IsValid(World) && !World->bIsTearingDown)
	{
		World->GetTimerManager().ClearTimer(PlaybackTimeout);
		if (IsValid(SequencePlayer)) SequencePlayer->StopAtCurrentTime();
		if (IsValid(PC) && PC->GetWorld() == World && PC->GetLocalPlayer() == PlaybackLocalPlayer.Get()
			&& IsValid(CinematicCamera) && PC->GetViewTarget() == CinematicCamera)
		{
			APawn* CurrentPawn = PC->GetPawn();
			AActor* Restore = nullptr;
			if (!bAvatarInvalidated && IsValid(CurrentPawn) && CurrentPawn == PlaybackPawn.Get())
				{
				Restore = PreviousViewTarget.Get();
				if (!IsValid(Restore)) Restore = CurrentPawn;
			}
			else if (IsValid(CurrentPawn))
				Restore = CurrentPawn;
			if (!IsValid(Restore) || Restore->GetWorld() != World) Restore = PC;
			PC->SetViewTarget(Restore);
		}
		if (IsValid(SequenceActor)) SequenceActor->Destroy();
		if (IsValid(CinematicCamera)) CinematicCamera->Destroy();
	}
	PlaybackTimeout.Invalidate();
	SequencePlayer = nullptr;
	SequenceActor = nullptr;
	CinematicCamera = nullptr;
	PlaybackController.Reset();
	PlaybackLocalPlayer.Reset();
	PlaybackPawn.Reset();
	PreviousViewTarget.Reset();
	PlaybackWorld.Reset();
}

void UNGPlayCinematicState::ResetRun()
{
	++RunSerial;
	bRunning = false;
	if (UWorld* World = PlaybackWorld.Get(); IsValid(World) && !World->bIsTearingDown)
		World->GetTimerManager().ClearTimer(CompletionTimer);
	CompletionTimer.Invalidate();
	ReleasePlayback();
	bAvatarInvalidated = false;
	bStoppedPending = false;
	PendingResult = NAME_None;
}

void UNGPlayCinematicState::Exit(FName Event)
{
	ResetRun();
	Super::Exit(Event);
}
