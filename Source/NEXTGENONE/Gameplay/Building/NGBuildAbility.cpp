#include "Gameplay/Building/NGBuildAbility.h"
#include "AbilitySystemComponent.h"
#include "Gameplay/Character/NextgenoneCharacter.h"

UNGBuildAbility::UNGBuildAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnlyTermination;
}

bool UNGBuildAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	const auto* Pawn = Info ? Cast<ANextgenoneCharacter>(Info->AvatarActor.Get()) : nullptr;
	const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
	return Pawn && ASC && Pawn->GetAbilitySystemComponent() == ASC && ASC->GetAvatarActor() == Pawn
		&& Pawn->Building->CanExecute(Action)
		&& Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, OptionalRelevantTags);
}

void UNGBuildAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	auto* Pawn = Info ? Cast<ANextgenoneCharacter>(Info->AvatarActor.Get()) : nullptr;
	const bool bExecuted = Pawn && Info->IsNetAuthority() && Pawn->Building->Execute(Action);
	EndAbility(Handle, Info, Activation, true, !bExecuted);
}
