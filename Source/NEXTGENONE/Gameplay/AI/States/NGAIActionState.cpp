#include "Gameplay/AI/States/NGAIActionState.h"

#include "Gameplay/AI/NGAIController.h"
#include "Gameplay/AI/NGAIEvents.h"
#include "Gameplay/AbilitySystem/NGPlayerAbilitySystem.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

TArray<FName> UNGAIActionState::GetDeclaredTransitionEvents() const
{
	return {NGAIEvents::Succeeded, NGAIEvents::Failed};
}

UWorld* UNGAIActionState::GetWorld() const
{
	if (const ANGAIController* Controller = Context.Get())
	{
		return Controller->GetWorld();
	}
	return Super::GetWorld();
}

void UNGAIActionState::BindNativeHost(ANGAIController* InController, FNGAIActionTransitionDelegate InOnTransition)
{
	Context = InController;
	NativeTransitionDelegate = MoveTemp(InOnTransition);
	bNativeHosted = true;
}

void UNGAIActionState::ClearNativeHost()
{
	bNativeHosted = false;
	NativeTransitionDelegate.Unbind();
	Context = nullptr;
}

void UNGAIActionState::NativeTick(float DeltaTime)
{
	if (bNativeHosted && bRunning)
	{
		Tick(DeltaTime);
	}
}

void UNGAIActionState::Enter()
{
	ResetAction();
	Super::Enter();
	ActionController = Context;
	ExpectedPawn = ActionController.IsValid() ? ActionController->GetPawn() : nullptr;
	ActionASC = ActionController.IsValid() ? ActionController->GetReadyAbilitySystem(ExpectedPawn.Get()) : nullptr;
	const auto* ProjectASC = Cast<UNGPlayerAbilitySystemComponent>(ActionASC.Get());
	AvatarGeneration = ProjectASC ? ProjectASC->GetAvatarGeneration() : 0;
	bRunning = true;
	Result = ENGAIActionResult::Running;
	ResultReason = NAME_None;
	if (!GetWorld() || !ProjectASC || !FMath::IsFinite(ActionTimeout) || ActionTimeout < .1f)
	{ FinishAction(ENGAIActionResult::Failed, TEXT("Action context or gameplay not ready")); return; }
	const uint64 StartedRun = RunSerial;
	GetWorld()->GetTimerManager().SetTimer(TimeoutTimer, FTimerDelegate::CreateWeakLambda(this, [this, StartedRun]()
	{
		if (StartedRun != RunSerial || !bRunning) return;
		if (!IsCurrentRun(StartedRun)) { ResetAction(); return; }
		FinishAction(ENGAIActionResult::Failed, TEXT("Action timed out"));
	}), ActionTimeout, false);
	StartAction();
}

bool UNGAIActionState::HasCurrentAvatar() const
{
	const auto* ProjectASC = Cast<UNGPlayerAbilitySystemComponent>(ActionASC.Get());
	return ActionController.IsValid() && ExpectedPawn.IsValid() && ProjectASC
		&& ActionController->GetPawn() == ExpectedPawn.Get() && ProjectASC->GetAvatarActor() == ExpectedPawn.Get()
		&& ExpectedPawn->GetController() == ActionController.Get()
		&& ProjectASC->GetAvatarGeneration() == AvatarGeneration;
}

bool UNGAIActionState::IsCurrentRun(uint64 Serial) const
{
	if (!bRunning || Serial != RunSerial || !HasCurrentAvatar())
		return false;
	if (bNativeHosted)
		return true;
	return GetParentFSM() && GetParentFSM()->GetActiveState() == this;
}

void UNGAIActionState::FinishAction(ENGAIActionResult Outcome, FName Reason, FName SuccessEvent)
{
	if (!bRunning || Outcome == ENGAIActionResult::Running) return;
	bRunning = false; // Cleanup may synchronously fire path/ability callbacks.
	Result = Outcome;
	ResultReason = Reason;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(TimeoutTimer);
	ReleaseActionResources();
	UE_LOG(LogTemp, Verbose, TEXT("AI action %s: result=%d reason=%s"), *GetName(), static_cast<int32>(Outcome), *Reason.ToString());
	const FName Event = Outcome == ENGAIActionResult::Succeeded
		? (SuccessEvent.IsNone() ? NGAIEvents::Succeeded : SuccessEvent)
		: NGAIEvents::Failed;
	if (!GetWorld() || Event.IsNone()) return;
	const uint64 CompletedRun = RunSerial;
	// Defer graph notification until Enter/activation/callback stacks have unwound.
	CompletionTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, CompletedRun, Event]()
	{
		if (CompletedRun != RunSerial || bRunning || !HasCurrentAvatar()) return;
		if (bNativeHosted)
		{
			NativeTransitionDelegate.ExecuteIfBound(Event);
			return;
		}
		if (!GetParentFSM() || GetParentFSM()->GetActiveState() != this) return;
		TriggerTransitionEvent(Event);
	}));
}

void UNGAIActionState::ResetAction()
{
	++RunSerial;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(TimeoutTimer);
		GetWorld()->GetTimerManager().ClearTimer(CompletionTimer);
	}
	if (!bRunning) return;
	bRunning = false;
	Result = ENGAIActionResult::Aborted;
	ResultReason = TEXT("State exited or execution invalidated");
	ReleaseActionResources();
}

void UNGAIActionState::Exit(FName Event)
{
	ResetAction();
	ActionController.Reset(); ExpectedPawn.Reset(); ActionASC.Reset();
	Super::Exit(Event);
}
