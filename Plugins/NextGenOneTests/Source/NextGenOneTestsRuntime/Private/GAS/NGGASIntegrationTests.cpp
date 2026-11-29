#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "Gameplay/Abilities/NGDeathAbility.h"
#include "Gameplay/AbilitySystem/NGPlayerAbilitySystem.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Equipment/NGEquipmentDefinition.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "GameFramework/PlayerController.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool ApplyDamageEffect(APawn* Target, UAbilitySystemComponent* Source, float Damage)
	{
		if (!IsValid(Target) || !Source)
		{
			return false;
		}
		UAbilitySystemComponent* TargetASC = Cast<IAbilitySystemInterface>(Target)
			? Cast<IAbilitySystemInterface>(Target)->GetAbilitySystemComponent()
			: nullptr;
		if (!TargetASC || TargetASC->GetAvatarActor() != Target)
		{
			return false;
		}
		FGameplayEffectContextHandle Context = Source->MakeEffectContext();
		Context.AddSourceObject(Target);
		const FGameplayEffectSpecHandle Spec = Source->MakeOutgoingSpec(UNGDamageEffect::StaticClass(), 1.f, Context);
		if (!Spec.IsValid())
		{
			return false;
		}
		Spec.Data->SetSetByCallerMagnitude(TAG_NGDamage, Damage);
		Source->ApplyGameplayEffectSpecToTarget(*Spec.Data, TargetASC);
		return true;
	}
}

// Runtime-compatible integration tests for NEXTGENONE GAS contracts.
// Uses CQTest's FActorTestSpawner for isolated UWorld + automatic teardown without PIE.
TEST_CLASS(FNGGASIntegrationTests, "NextGenOne.GAS.Integration")
{
	FActorTestSpawner Spawner;

	APlayerController* TargetPC = nullptr;
	ANextgenonePlayerState* TargetPS = nullptr;
	ANextgenoneCharacter* TargetPawn = nullptr;

	APlayerController* SourcePC = nullptr;
	ANextgenonePlayerState* SourcePS = nullptr;
	ANextgenoneCharacter* SourcePawn = nullptr;

	BEFORE_EACH()
	{
		TargetPC = &Spawner.SpawnActor<APlayerController>();
		TargetPS = &Spawner.SpawnActor<ANextgenonePlayerState>();
		TargetPawn = &Spawner.SpawnActor<ANextgenoneCharacter>();
		TargetPC->PlayerState = TargetPS;
		TargetPC->Possess(TargetPawn);

		SourcePC = &Spawner.SpawnActor<APlayerController>();
		SourcePS = &Spawner.SpawnActor<ANextgenonePlayerState>();
		SourcePawn = &Spawner.SpawnActor<ANextgenoneCharacter>();
		SourcePC->PlayerState = SourcePS;
		SourcePC->Possess(SourcePawn);
	}

	TEST_METHOD(Damage_AbsorbsShieldFirst_ThenHealth_AndBlocksCorpseDamage)
	{
		UAbilitySystemComponent* SourceASC = SourcePS->GetAbilitySystemComponent();
		ASSERT_THAT(IsNotNull(SourceASC));

		const float InitialShield = TargetPawn->GetShield();
		const float InitialHealth = TargetPawn->GetHealth();
		ASSERT_THAT(IsTrue(InitialShield > 10.f));
		ASSERT_THAT(IsTrue(InitialHealth > 10.f));

		// 1. Partial damage absorbed fully by Shield.
		const float ShieldDamage = 10.f;
		ASSERT_THAT(IsTrue(ApplyDamageEffect(TargetPawn, SourceASC, ShieldDamage)));
		ASSERT_THAT(IsNear(InitialShield - ShieldDamage, TargetPawn->GetShield(), KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(InitialHealth, TargetPawn->GetHealth(), KINDA_SMALL_NUMBER));

		// 2. Overflow damage depletes remaining Shield and reduces Health.
		const float RemainingShield = TargetPawn->GetShield();
		const float HealthChip = 15.f;
		ASSERT_THAT(IsTrue(ApplyDamageEffect(TargetPawn, SourceASC, RemainingShield + HealthChip)));
		ASSERT_THAT(IsNear(0.f, TargetPawn->GetShield(), KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(InitialHealth - HealthChip, TargetPawn->GetHealth(), KINDA_SMALL_NUMBER));

		// 3. Lethal damage clamps Health to 0; Dead tag blocks further UNGHealthSet damage.
		const float Overkill = TargetPawn->GetHealth() + 50.f;
		ASSERT_THAT(IsTrue(ApplyDamageEffect(TargetPawn, SourceASC, Overkill)));
		ASSERT_THAT(IsNear(0.f, TargetPawn->GetHealth(), KINDA_SMALL_NUMBER));

		// Apply UNGDeadStateEffect and verify UNGHealthSet ignores subsequent damage.
		UAbilitySystemComponent* TargetASC = TargetPS->GetAbilitySystemComponent();
		const FGameplayEffectSpecHandle DeadSpec = TargetASC->MakeOutgoingSpec(
			UNGDeadStateEffect::StaticClass(), 1.f, TargetASC->MakeEffectContext());
		ASSERT_THAT(IsTrue(DeadSpec.IsValid()));
		TargetASC->ApplyGameplayEffectSpecToSelf(*DeadSpec.Data);
		ASSERT_THAT(IsTrue(TargetASC->HasMatchingGameplayTag(TAG_NGDead)));

		ASSERT_THAT(IsTrue(ApplyDamageEffect(TargetPawn, SourceASC, 10.f)));
		ASSERT_THAT(IsNear(0.f, TargetPawn->GetHealth(), KINDA_SMALL_NUMBER));
	}

	TEST_METHOD(AbilitySet_GiveAndRemove_ManagesAbilitiesAndEffectsIdempotently)
	{
		UAbilitySystemComponent* ASC = TargetPS->GetAbilitySystemComponent();
		ASSERT_THAT(IsNotNull(ASC));

		FNGAbilityGrant Grant;
		Grant.Ability = UGameplayAbility::StaticClass();
		Grant.InputTag = TAG_NGFireInput;
		Grant.Level = 1;

		FNGGrantedHandles Handles;
		const FGameplayAbilitySpecHandle AbilityHandle = Grant.Give(ASC, TargetPawn);
		ASSERT_THAT(IsTrue(AbilityHandle.IsValid()));
		Handles.Abilities.Add(AbilityHandle);

		const FGameplayEffectSpecHandle EffectSpec = ASC->MakeOutgoingSpec(
			UNGDeadStateEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
		ASSERT_THAT(IsTrue(EffectSpec.IsValid()));
		const FActiveGameplayEffectHandle EffectHandle = ASC->ApplyGameplayEffectSpecToSelf(*EffectSpec.Data);
		ASSERT_THAT(IsTrue(EffectHandle.IsValid()));
		Handles.Effects.Add(EffectHandle);

		ASSERT_THAT(IsNotNull(ASC->FindAbilitySpecFromHandle(AbilityHandle)));
		ASSERT_THAT(IsTrue(ASC->HasMatchingGameplayTag(TAG_NGDead)));

		// Remove granted handles and verify both ability and effect are cleaned up.
		Handles.Remove(ASC);
		ASSERT_THAT(IsNull(ASC->FindAbilitySpecFromHandle(AbilityHandle)));
		ASSERT_THAT(IsFalse(ASC->HasMatchingGameplayTag(TAG_NGDead)));

		// Repeated removal must be safe (idempotent).
		Handles.Remove(ASC);
		ASSERT_THAT(IsNull(ASC->FindAbilitySpecFromHandle(AbilityHandle)));
	}

	TEST_METHOD(Respawn_RebindsPlayerStateASC_AndIsolatesOldPawn)
	{
		auto* PlayerASC = Cast<UNGPlayerAbilitySystemComponent>(TargetPS->GetAbilitySystemComponent());
		ASSERT_THAT(IsNotNull(PlayerASC));
		ASSERT_THAT(AreEqual(static_cast<AActor*>(TargetPawn), PlayerASC->GetAvatarActor()));
		const uint32 InitialGeneration = PlayerASC->GetAvatarGeneration();
		ASSERT_THAT(IsTrue(InitialGeneration >= 1u));

		// Damage first life before unpossessing.
		ASSERT_THAT(IsTrue(ApplyDamageEffect(TargetPawn, SourcePS->GetAbilitySystemComponent(), 25.f)));
		ASSERT_THAT(IsTrue(TargetPawn->GetShield() < TargetPawn->GetMaxShield()));

		// Simulate respawn: unpossess old pawn and possess a fresh pawn.
		TargetPC->UnPossess();
		ANextgenoneCharacter& NewPawn = Spawner.SpawnActor<ANextgenoneCharacter>();
		TargetPC->Possess(&NewPawn);

		ASSERT_THAT(AreEqual(static_cast<AActor*>(&NewPawn), PlayerASC->GetAvatarActor()));
		ASSERT_THAT(AreEqual(InitialGeneration + 1u, PlayerASC->GetAvatarGeneration()));
		ASSERT_THAT(IsNear(NewPawn.GetMaxHealth(), NewPawn.GetHealth(), KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(NewPawn.GetMaxShield(), NewPawn.GetShield(), KINDA_SMALL_NUMBER));

		// Damage targeting the old pawn (SourceObject = TargetPawn) must not affect the new life.
		ASSERT_THAT(IsFalse(ApplyDamageEffect(TargetPawn, SourcePS->GetAbilitySystemComponent(), 50.f)));
		const FGameplayEffectContextHandle StaleContext = SourcePS->GetAbilitySystemComponent()->MakeEffectContext();
		FGameplayEffectContextHandle MutableContext = StaleContext;
		MutableContext.AddSourceObject(TargetPawn);
		const FGameplayEffectSpecHandle StaleSpec = SourcePS->GetAbilitySystemComponent()->MakeOutgoingSpec(
			UNGDamageEffect::StaticClass(), 1.f, MutableContext);
		ASSERT_THAT(IsTrue(StaleSpec.IsValid()));
		StaleSpec.Data->SetSetByCallerMagnitude(TAG_NGDamage, 50.f);
		SourcePS->GetAbilitySystemComponent()->ApplyGameplayEffectSpecToTarget(*StaleSpec.Data, PlayerASC);

		ASSERT_THAT(IsNear(NewPawn.GetMaxHealth(), NewPawn.GetHealth(), KINDA_SMALL_NUMBER));
		ASSERT_THAT(IsNear(NewPawn.GetMaxShield(), NewPawn.GetShield(), KINDA_SMALL_NUMBER));
	}

	TEST_METHOD(Death_StateAndAbilityContract_RejectsLivingAvatar_AndAppliesDeadState)
	{
		UAbilitySystemComponent* ASC = TargetPS->GetAbilitySystemComponent();
		ASSERT_THAT(IsNotNull(ASC));

		// UNGDeathAbility must refuse activation while the avatar is alive (missing TAG_NGDead & Dead FSM state).
		const FGameplayAbilitySpecHandle DeathHandle = ASC->GiveAbility(FGameplayAbilitySpec(UNGDeathAbility::StaticClass(), 1));
		ASSERT_THAT(IsTrue(DeathHandle.IsValid()));
		ASSERT_THAT(IsFalse(ASC->TryActivateAbility(DeathHandle)));

		// NotifyDeath transitions the state machine and applies dead state tag via UNGDeadStateEffect.
		TargetPawn->CharacterStateMachine->NotifyDeath();
		const FGameplayEffectSpecHandle DeadSpec = ASC->MakeOutgoingSpec(
			UNGDeadStateEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
		ASSERT_THAT(IsTrue(DeadSpec.IsValid()));
		ASC->ApplyGameplayEffectSpecToSelf(*DeadSpec.Data);

		ASSERT_THAT(IsTrue(ASC->HasMatchingGameplayTag(TAG_NGDead)));
		ASSERT_THAT(IsTrue(TargetPawn->IsDead()));
	}

	TEST_METHOD(EquipmentDefinition_ResolveResources_GrantsAndRemovesAbilitySetCleanly)
	{
		UAbilitySystemComponent* ASC = TargetPS->GetAbilitySystemComponent();
		ASSERT_THAT(IsNotNull(ASC));

		UNGEquipmentAbilitySet* AbilitySet = NewObject<UNGEquipmentAbilitySet>();
		FNGEquipmentAbilityGrant SetGrant;
		SetGrant.Grant.Ability = UGameplayAbility::StaticClass();
		SetGrant.Grant.InputTag = TAG_NGFireInput;
		SetGrant.Grant.Level = 1;
		AbilitySet->Abilities.Add(SetGrant);
		AbilitySet->Effects.Add(UNGDeadStateEffect::StaticClass());

		UNGEquipmentDefinition* EquipDef = NewObject<UNGEquipmentDefinition>();
		EquipDef->AbilitySets.Add(AbilitySet);

		TArray<FNGEquipmentAbilityGrant> ResolvedAbilities;
		TArray<TSubclassOf<UGameplayEffect>> ResolvedEffects;
		EquipDef->ResolveResources(ResolvedAbilities, ResolvedEffects);
		ASSERT_THAT(AreEqual(1, ResolvedAbilities.Num()));
		ASSERT_THAT(AreEqual(1, ResolvedEffects.Num()));

		FNGGrantedHandles Handles;
		for (const FNGEquipmentAbilityGrant& Entry : ResolvedAbilities)
		{
			const FGameplayAbilitySpecHandle SpecHandle = Entry.Grant.Give(ASC, EquipDef);
			ASSERT_THAT(IsTrue(SpecHandle.IsValid()));
			Handles.Abilities.Add(SpecHandle);
		}
		for (const TSubclassOf<UGameplayEffect>& EffectClass : ResolvedEffects)
		{
			const FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(EffectClass, 1.f, ASC->MakeEffectContext());
			ASSERT_THAT(IsTrue(Spec.IsValid()));
			const FActiveGameplayEffectHandle EffectHandle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data);
			ASSERT_THAT(IsTrue(EffectHandle.IsValid()));
			Handles.Effects.Add(EffectHandle);
		}

		// Verify exact single grant for TAG_NGFireInput and active Dead tag, then remove cleanly.
		int32 MatchingInputCount = 0;
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (Spec.GetDynamicSpecSourceTags().HasTagExact(TAG_NGFireInput))
			{
				++MatchingInputCount;
			}
		}
		ASSERT_THAT(AreEqual(1, MatchingInputCount));
		ASSERT_THAT(IsTrue(ASC->HasMatchingGameplayTag(TAG_NGDead)));

		Handles.Remove(ASC);
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			ASSERT_THAT(IsFalse(Spec.GetDynamicSpecSourceTags().HasTagExact(TAG_NGFireInput)));
		}
		ASSERT_THAT(IsFalse(ASC->HasMatchingGameplayTag(TAG_NGDead)));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
