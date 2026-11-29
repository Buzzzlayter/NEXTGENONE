#include "Gameplay/Interaction/NGInteraction.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Gameplay/Player/NGPlayerContext.h"
#include "AbilitySystemComponent.h"
#include "Gameplay/Interaction/NGItemPickup.h"
#include "Engine/OverlapResult.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Input/PlayerInputSubsystem.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif


namespace
{
    FGameplayTagContainer DefaultInteractionInterruptions()
    {
        FGameplayTagContainer Tags;
        Tags.AddTag(TAG_NGInteractionBlocked); Tags.AddTag(TAG_NGDead);
        Tags.AddTag(TAG_NGDashActive); Tags.AddTag(TAG_NGMantleActive);
        Tags.AddTag(TAG_NGReloadActive);
		Tags.AddTag(TAG_NGRollActive); Tags.AddTag(TAG_NGRagdollActive);
        return Tags;
    }
}

bool ANGInteractableActor::ExecuteInteraction(APawn* Pawn, TFunctionRef<bool()> Prepare, TFunctionRef<bool()> Execute)
{
	if (!HasAuthority() || !IsValid(this) || !IsValid(Pawn) || !Pawn->HasAuthority()
		|| Pawn->GetWorld() != GetWorld() || bInteractionInProgress) return false;
	TGuardValue<bool> Guard(bInteractionInProgress, true);
	if (!Prepare() || !IsValid(this) || !IsValid(Pawn)) return false;
	ExecutingInteractor = Pawn;
	ON_SCOPE_EXIT { ExecutingInteractor.Reset(); };
	return Execute();
}

bool ANGInteractableActor::IsExecutingInteraction(const APawn* Pawn) const
{
	const auto* Interaction = IsValid(Pawn) ? Pawn->FindComponentByClass<UNGInteractionComponent>() : nullptr;
	return bInteractionInProgress && ExecutingInteractor.Get() == Pawn && Interaction
		&& Pawn->GetWorld() == GetWorld() && Interaction->IsCurrentInteractor();
}

bool UNGInteractionComponent::IsCurrentInteractor(bool bAuthority) const
{
	const auto* Pawn = Cast<APawn>(GetOwner());
	const auto* ASC = NGPlayerContext::GetCurrentASC(Pawn, bAuthority);
	return ASC && !ASC->HasMatchingGameplayTag(TAG_NGDead) && !ASC->HasAnyMatchingGameplayTags(InterruptingTags)
		&& ASC->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()) > 0.f;
}

AActor* UNGInteractionComponent::FindTarget() const
{
	auto* Pawn = Cast<APawn>(GetOwner());
	if (!IsCurrentInteractor(false) || !FMath::IsFinite(MaxDistance)) return nullptr;

	const FVector Center = Pawn->GetActorLocation();
	const float Range = FMath::Clamp(MaxDistance, 50.f, 500.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NGInteraction), false, Pawn);
	TArray<AActor*> Attached;
	Pawn->GetAttachedActors(Attached);
	Params.AddIgnoredActors(Attached);

	TArray<FOverlapResult> Nearby;
	GetWorld()->OverlapMultiByChannel(Nearby, Center, FQuat::Identity, NGInteractionChannel, FCollisionShape::MakeSphere(Range), Params);
	AActor* ClosestTarget = nullptr;
	double ClosestDistanceSquared = TNumericLimits<double>::Max();
	for (const FOverlapResult& Overlap : Nearby)
	{
		auto* Candidate = Overlap.GetActor();
		if (!IsValid(Candidate)) continue;
		const double DistanceSquared = FVector::DistSquared(Center, Candidate->GetActorLocation());
		if (DistanceSquared >= ClosestDistanceSquared || !ValidateTarget(Candidate)
			|| !INGInteractable::Execute_CanInteract(Candidate, Pawn)) continue;

		ClosestTarget = Candidate;
		ClosestDistanceSquared = DistanceSquared;
	}
	return ClosestTarget;
}
bool UNGInteractionComponent::ValidateTarget(AActor* Target) const
{
	const auto* Pawn = Cast<APawn>(GetOwner());
	if (!IsCurrentInteractor(false) || !IsValid(Target) || !Target->IsA<ANGInteractableActor>() || Target->GetWorld()!=GetWorld() || !Target->GetIsReplicated() || !Target->Implements<UNGInteractable>() || !FMath::IsFinite(MaxDistance)) return false;
	if (FVector::DistSquared(Pawn->GetActorLocation(),Target->GetActorLocation())>FMath::Square(FMath::Clamp(MaxDistance,50.f,500.f))) return false;
	FVector Eye;
	FRotator EyeRotation;
	Pawn->GetActorEyesViewPoint(Eye, EyeRotation);
	if (Eye.ContainsNaN() || Target->GetActorLocation().ContainsNaN()) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NGInteractionLOS),false,Pawn);
	TArray<AActor*> Attached; Pawn->GetAttachedActors(Attached); Params.AddIgnoredActors(Attached);
	FHitResult Hit; GetWorld()->LineTraceSingleByChannel(Hit,Eye,Target->GetActorLocation(),NGInteractionChannel,Params);
	return !Hit.bBlockingHit || Hit.GetActor()==Target;
}
UNGInteractionComponent::UNGInteractionComponent()
{
	DroppedPickupClass = ANGItemPickup::StaticClass();
	InterruptingTags = DefaultInteractionInterruptions();
	SetIsReplicatedByDefault(true); PrimaryComponentTick.bCanEverTick=true; PrimaryComponentTick.TickInterval=.1f;
}
#if WITH_EDITOR
EDataValidationResult UNGInteractionComponent::IsDataValid(FDataValidationContext& ValidationContext) const
{
	const auto Parent = Super::IsDataValid(ValidationContext);
	if (!DroppedPickupClass || DroppedPickupClass->HasAnyClassFlags(CLASS_Abstract))
	{
		ValidationContext.AddError(FText::FromString(TEXT("Interaction requires a concrete DroppedPickupClass; assign its Blueprint here to include it in cook.")));
		return EDataValidationResult::Invalid;
	}
	return Parent == EDataValidationResult::Invalid ? Parent : EDataValidationResult::Valid;
}
#endif
void UNGInteractionComponent::BindAbilitySystem(UAbilitySystemComponent* ASC)
{
    if (BoundASC.Get() == ASC) return;
    if (auto* Previous = BoundASC.Get())
        for (const auto& Pair : TagHandles)
            Previous->RegisterGameplayTagEvent(Pair.Key).Remove(Pair.Value);
    TagHandles.Reset();
    BoundASC = ASC;
    if (!ASC) { EndInteraction(); return; }
    for (const auto& Tag : InterruptingTags)
        TagHandles.Add(Tag, ASC->RegisterGameplayTagEvent(Tag).AddUObject(this, &ThisClass::BlockingTagChanged));
    if (IsInteractionBlocked()) EndInteraction();
}

bool UNGInteractionComponent::IsInteractionBlocked() const
{
    const auto* ASC = BoundASC.Get();
    return ASC && ASC->GetAvatarActor() == GetOwner() && ASC->HasAnyMatchingGameplayTags(InterruptingTags);
}

void UNGInteractionComponent::BlockingTagChanged(FGameplayTag Tag, int32 Count)
{
    if (Count > 0 && IsInteractionBlocked()) EndInteraction();
}

void UNGInteractionComponent::EndInteraction()
{
    if (bEndingInteraction) return;
    TGuardValue<bool> Guard(bEndingInteraction, true);
    const auto Previous = Context;
    Context = {}; // Clear first: cancellation and session cleanup may re-enter gameplay code.
    if (auto* ASC = BoundASC.Get(); ASC && ASC->GetAvatarActor() == GetOwner() && GetOwner()->HasAuthority())
    {
        FGameplayTagContainer AbilityTags; AbilityTags.AddTag(TAG_NGInteractionAbility);
        ASC->CancelAbilities(&AbilityTags);
    }
    if (Previous.Type.IsValid())
    {
        OnContextChanged.Broadcast();
        OnInteractionEnded.Broadcast(Previous.Source.Get());
    }
}

void UNGInteractionComponent::SetConfirmedContext(FGameplayTag Type, AActor* Target, UObject* Source)
{
    Context.Type = Type; Context.Target = Target; Context.Source = Source;
    if (IsInteractionBlocked()) { EndInteraction(); return; }
    OnContextChanged.Broadcast();
}
void UNGInteractionComponent::ClearContext(UObject* ExpectedSource)
{
    if (Context.Source.Get() != ExpectedSource) return;
    Context = {};
    OnContextChanged.Broadcast();
}
void UNGInteractionComponent::TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* ThisTick)
{
	Super::TickComponent(Delta,Tick,ThisTick);
	const auto* Pawn = Cast<APawn>(GetOwner());
	const auto* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	const auto* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	const auto* Input = LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerInputSubsystem>() : nullptr;
	if (!LocalPlayer || (Input && Input->IsGameplayInputBlocked())) { UpdateFocus(nullptr); return; }
	UpdateFocus(FindTarget());
}
void UNGInteractionComponent::UpdateFocus(AActor* Target)
{
	auto* Pawn = Cast<APawn>(GetOwner());
	FText Prompt = Target ? INGInteractable::Execute_GetInteractionPrompt(Target, Pawn) : FText::GetEmpty();
	if (Target && Prompt.IsEmptyOrWhitespace())
		Prompt = NSLOCTEXT("NEXTGENONE", "InteractionDefaultLabel", "Interact");
	const bool bAvailable = Target && INGInteractable::Execute_CanInteract(Target, Pawn);
	auto* Previous = FocusedActor.Get();
	const bool bTargetChanged = Previous != Target;
	if (!bTargetChanged && FocusedPrompt.EqualTo(Prompt) && bFocusedAvailable == bAvailable) return;

	FocusedActor = Target;
	FocusedPrompt = Prompt;
	bFocusedAvailable = bAvailable;
	if (bTargetChanged)
	{
		if (Previous)
		{
			INGInteractable::Execute_SetInteractionFocus(Previous, Pawn, false);
			if (auto* Interactable = Cast<ANGInteractableActor>(Previous))
				Interactable->OnInteractionFocus.Broadcast(Pawn, false, FText::GetEmpty(), false);
		}
		if (Target) INGInteractable::Execute_SetInteractionFocus(Target, Pawn, true);
	}
	if (auto* Interactable = Cast<ANGInteractableActor>(Target))
		Interactable->OnInteractionFocus.Broadcast(Pawn, true, Prompt, bAvailable);
	OnFocusChanged.Broadcast(Target, Prompt, bAvailable);
}

void UNGInteractionComponent::EndPlay(EEndPlayReason::Type Reason) { EndInteraction(); BindAbilitySystem(nullptr); UpdateFocus(nullptr); Super::EndPlay(Reason); }
void UNGInteractionComponent::RequestInteract()
{
	auto* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled())) return;

	const auto* Controller = Cast<APlayerController>(Pawn->GetController());
	const auto* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	const auto* Input = LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerInputSubsystem>() : nullptr;
	if (Input && Input->IsGameplayInputBlocked()) return;

	AActor* Target = LocalPlayer ? FocusedActor.Get() : FindTarget();
	if (!IsValid(Target) || (LocalPlayer && (!bFocusedAvailable || !ValidateTarget(Target))))
	{
		OnInteractionResult.Broadcast(false);
		return;
	}

	if (Pawn->HasAuthority()) ServerRequestInteract_Implementation(Pawn, Target);
	else ServerRequestInteract(Pawn, Target);
}
void UNGInteractionComponent::ServerRequestInteract_Implementation(APawn* ExpectedPawn,AActor* ProposedTarget)
{
	auto* Pawn=Cast<APawn>(GetOwner());
	if (Pawn!=ExpectedPawn || !IsCurrentInteractor()) return;
	auto* ASC = NGPlayerContext::GetCurrentASC(Pawn, true);
	if (!ASC) return;
	FGameplayEventData Event; Event.EventTag=TAG_NGInteractEvent; Event.Instigator=Pawn; Event.Target=ProposedTarget;
	ASC->HandleGameplayEvent(TAG_NGInteractEvent,&Event);
}
void UNGInteractionComponent::ClientInteractionResult_Implementation(bool bSuccess) { OnInteractionResult.Broadcast(bSuccess); }
