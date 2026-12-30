#pragma once

#include "Abilities/GameplayAbility.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "NGBuildAbility.generated.h"

UCLASS(Blueprintable, PrioritizeCategories=("Building"))
class NEXTGENONE_API UNGBuildAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UNGBuildAbility();

	virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category=Building)
	ENGBuildAction Action = ENGBuildAction::Toggle;
};
