#include "Gameplay/GameModes/NextgenoneGameMode.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Player/NextgenonePlayerController.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "Gameplay/GameModes/NGSpawnWorldSubsystem.h"
#include "Engine/World.h"
#if WITH_EDITOR
#include "Engine/PlayerStartPIE.h"
#endif
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerStart.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "Gameplay/Teams/NGTeamComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "TimerManager.h"

APawn* ANextgenoneGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	const auto* PlayerStart = Cast<APlayerStart>(StartSpot);
#if WITH_EDITOR
	if (StartSpot && StartSpot->IsA<APlayerStartPIE>())
		return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
#endif
	if (!PlayerStart)
		return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);

	const auto* CustomStart = Cast<ANGPlayerStart>(PlayerStart);
	const auto& Placement = CustomStart ? CustomStart->Placement : DefaultPlacement;
	const UClass* PawnClass = GetDefaultPawnClassForController(NewPlayer);
	const auto* Template = PawnClass ? Cast<ANextgenoneCharacter>(PawnClass->GetDefaultObject()) : nullptr;
	const auto* Spawns = GetWorld()->GetSubsystem<UNGSpawnWorldSubsystem>();
	FTransform Transform;
	if (!Template || !Spawns || !Spawns->FindSpawnTransform(PlayerStart->GetActorTransform(), *Template, Placement, Transform))
	{
		// Preserve standard UE spawning on maps without a gravity source or suitable terrain.
		return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
	}
	return SpawnDefaultPawnAtTransform(NewPlayer, Transform);
}

void ANextgenoneGameMode::InitStartSpot_Implementation(AActor* StartSpot, AController* NewPlayer)
{
	Super::InitStartSpot_Implementation(StartSpot, NewPlayer);

	const auto* PlayerStart = Cast<APlayerStart>(StartSpot);
	auto* Team = UNGTeamComponent::Find(NewPlayer);
	if (!Team || !Team->GetTeamName().IsNone()) return;

	if (PlayerStart && !PlayerStart->PlayerStartTag.IsNone())
		Team->SetTeamName(PlayerStart->PlayerStartTag);
	else if (!DefaultPlayerTeamName.IsNone())
		Team->SetTeamName(DefaultPlayerTeamName);
}

ANextgenoneGameMode::ANextgenoneGameMode()
{
	DefaultPawnClass = ANextgenoneCharacter::StaticClass();
	PlayerControllerClass = ANextgenonePlayerController::StaticClass();
	PlayerStateClass = ANextgenonePlayerState::StaticClass();
	HUDClass = AHUD::StaticClass();
}

void ANextgenoneGameMode::RestartPlayer(AController* NewPlayer)
{
	ClearRespawn(NewPlayer);
	Super::RestartPlayer(NewPlayer);
	auto* Player = Cast<APlayerController>(NewPlayer);
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (auto* Machine = Pawn ? Pawn->FindComponentByClass<UNGCharacterStateMachineComponent>() : nullptr)
	{
		Machine->OnStateChanged.RemoveAll(this);
		const TWeakObjectPtr<APawn> WeakPawn(Pawn);
		Machine->OnStateChanged.AddWeakLambda(this, [this, WeakPawn](FGameplayTag, FGameplayTag Current)
		{
			if (Current.MatchesTag(TAG_NGDead)) ScheduleRespawn(WeakPawn.Get());
		});
		if (Machine->HasStateTag(TAG_NGDead)) ScheduleRespawn(Pawn);
	}
}

void ANextgenoneGameMode::ScheduleRespawn(APawn* DeadPawn)
{
	auto* Player = IsValid(DeadPawn) ? Cast<APlayerController>(DeadPawn->GetController()) : nullptr;
	if (!HasAuthority() || !IsValid(Player) || Player->IsActorBeingDestroyed()
		|| Player->GetPawn() != DeadPawn || RespawnTimers.Contains(Player)) return;
	const auto* Machine = DeadPawn->FindComponentByClass<UNGCharacterStateMachineComponent>();
	if (!Machine || !Machine->HasStateTag(TAG_NGDead)) return;
	const TWeakObjectPtr<APlayerController> WeakPlayer(Player);
	const TWeakObjectPtr<APawn> WeakPawn(DeadPawn);
	FTimerHandle& Timer = RespawnTimers.Add(WeakPlayer);
	GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [this, WeakPlayer, WeakPawn]()
	{
		RespawnTimers.Remove(WeakPlayer);
		auto* PC = WeakPlayer.Get();
		auto* Corpse = WeakPawn.Get();
		if (!IsValid(PC) || PC->IsActorBeingDestroyed() || !IsValid(Corpse) || PC->GetPawn() != Corpse
			|| Corpse->GetController() != PC || !PC->PlayerState) return;
		auto* DeadMachine = Corpse->FindComponentByClass<UNGCharacterStateMachineComponent>();
		if (!DeadMachine || !DeadMachine->HasStateTag(TAG_NGDead) || !DeadMachine->CanReleaseAvatar()) return;
		DeadMachine->OnStateChanged.RemoveAll(this);
		// UnPossessed releases only this body's GAS/state resources before the new Avatar is initialized.
		PC->UnPossess();
		Corpse->SetLifeSpan(FMath::IsFinite(CorpseLifetime) ? FMath::Max(1.f, CorpseLifetime) : 15.f);
		RestartPlayer(PC);
		if (!PC->GetPawn()) UE_LOG(LogTemp, Warning, TEXT("Respawn failed for %s: check PlayerStart and DefaultPawnClass."), *GetNameSafe(PC));
	}), FMath::IsFinite(RespawnDelay) ? FMath::Max(.1f, RespawnDelay) : 3.f, false);
}

void ANextgenoneGameMode::ClearRespawn(AController* Controller)
{
	auto* Player = Cast<APlayerController>(Controller);
	if (!Player) return;
	if (auto* Timer = RespawnTimers.Find(Player)) GetWorldTimerManager().ClearTimer(*Timer);
	RespawnTimers.Remove(Player);
	if (APawn* Pawn = Player->GetPawn())
		if (auto* Machine = Pawn->FindComponentByClass<UNGCharacterStateMachineComponent>())
			Machine->OnStateChanged.RemoveAll(this);
}

void ANextgenoneGameMode::Logout(AController* Exiting)
{
	ClearRespawn(Exiting);
	Super::Logout(Exiting);
}

void ANextgenoneGameMode::EndPlay(EEndPlayReason::Type Reason)
{
	for (auto& Entry : RespawnTimers) GetWorldTimerManager().ClearTimer(Entry.Value);
	RespawnTimers.Reset();
	Super::EndPlay(Reason);
}
