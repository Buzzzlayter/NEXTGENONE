#pragma once

#include "CoreMinimal.h"

class AActor;
class AController;
class APawn;
class UAbilitySystemComponent;
struct FHitResult;

namespace NGDamage
{
	UAbilitySystemComponent* FindLivingAbilitySystem(APawn* Target);

	/** Server-only GAS damage; a corpse cannot forward damage to its PlayerState's next Avatar. */
	NEXTGENONE_API bool ApplyToPawn(APawn* Target, UAbilitySystemComponent* Source, float Damage, const FHitResult* Hit = nullptr);

	/** Server-only damage to non-pawn world structures/actors via AActor::TakeDamage. */
	bool ApplyToActor(AActor* Target, AController* Instigator, AActor* Causer, float Damage, const FHitResult* Hit = nullptr);
}
