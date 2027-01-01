#include "Gameplay/Combat/NGDamage.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/NGAbilitySystem.h"
#include "Engine/DamageEvents.h"
#include "Gameplay/AI/Memory/NGAIMemoryComponent.h"
#include "Gameplay/Teams/NGTeamComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "GameFramework/Pawn.h"

UAbilitySystemComponent* NGDamage::FindLivingAbilitySystem(APawn* Target)
{
	if (!IsValid(Target)) return nullptr;
	auto* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (!TargetASC || TargetASC->GetAvatarActor() != Target || TargetASC->HasMatchingGameplayTag(TAG_NGDead)
		|| TargetASC->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()) <= 0.f) return nullptr;
	return TargetASC;
}

bool NGDamage::ApplyToPawn(APawn* Target, UAbilitySystemComponent* Source, float Damage, const FHitResult* Hit)
{
	if (!Source || !Source->IsOwnerActorAuthoritative() || !FMath::IsFinite(Damage) || Damage <= 0) return false;
	auto* TargetASC = FindLivingAbilitySystem(Target);
	if (!TargetASC || !Target->HasAuthority()) return false;
	AActor* SourceActor = Source->GetAvatarActor() ? Source->GetAvatarActor() : Source->GetOwnerActor();
	if (SourceActor && Target != SourceActor)
	{
		if (const auto* SourceTeam = UNGTeamComponent::Find(SourceActor);
			SourceTeam && SourceTeam->GetAttitudeTowards(Target) == ETeamAttitude::Friendly)
		{
			return false;
		}
	}
	auto Context = Source->MakeEffectContext(); Context.AddSourceObject(Target);
	if (Hit) Context.AddHitResult(*Hit);
	auto Spec = Source->MakeOutgoingSpec(UNGDamageEffect::StaticClass(), 1.f, Context);
	if (!Spec.IsValid()) return false;
	Spec.Data->SetSetByCallerMagnitude(TAG_NGDamage, Damage);
	Source->ApplyGameplayEffectSpecToTarget(*Spec.Data, TargetASC);
	if (APawn* SourcePawn = Cast<APawn>(SourceActor); SourcePawn && SourcePawn != Target)
	{
		UNGAIMemoryComponent::NotifySquadOfHostile(Target, SourcePawn);
	}
	return true;
}

bool NGDamage::ApplyToActor(AActor* Target, AController* Instigator, AActor* Causer, float Damage, const FHitResult* Hit)
{
	if (!IsValid(Target) || !Target->HasAuthority() || !FMath::IsFinite(Damage) || Damage <= 0.f) return false;
	if (Hit)
	{
		FPointDamageEvent Event(Damage, *Hit, (Hit->TraceEnd - Hit->TraceStart).GetSafeNormal(), nullptr);
		return Target->TakeDamage(Damage, Event, Instigator, Causer) > 0.f;
	}
	FDamageEvent Event;
	return Target->TakeDamage(Damage, Event, Instigator, Causer) > 0.f;
}
