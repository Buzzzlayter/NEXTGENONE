#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "Gameplay/Abilities/NGWeaponAbilities.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Combat/NGBallisticWeaponDefinition.h"
#include "Gameplay/Combat/NGCombat.h"
#include "Gameplay/Inventory/NGPlayerInventoryManagerComponent.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "GameplayTags/NGGameplayTags.h"
#include "GameFramework/PlayerController.h"

#if WITH_DEV_AUTOMATION_TESTS

TEST_CLASS(FNGCombatIntegrationTests, "NextGenOne.Combat.Integration")
{
	FActorTestSpawner Spawner;

	APlayerController* PC = nullptr;
	ANextgenonePlayerState* PS = nullptr;
	ANextgenoneCharacter* Pawn = nullptr;

	BEFORE_EACH()
	{
		PC = &Spawner.SpawnActor<APlayerController>();
		UClass* PSClass = StaticLoadClass(ANextgenonePlayerState::StaticClass(), nullptr,
			TEXT("/Game/Gameplay/BP_NextgenonePlayerState.BP_NextgenonePlayerState_C"));
		PS = PSClass
			? &Spawner.SpawnActor<ANextgenonePlayerState>(FActorSpawnParameters(), PSClass)
			: &Spawner.SpawnActor<ANextgenonePlayerState>();
		Pawn = &Spawner.SpawnActor<ANextgenoneCharacter>();
		PC->PlayerState = PS;
		PC->Possess(Pawn);
	}

	TEST_METHOD(BallisticWeaponDefinition_ValidateDefinition_ChecksContract)
	{
		UNGBallisticWeaponDefinition* Def = NewObject<UNGBallisticWeaponDefinition>();
		FString Error;
		// Default definition without SlotTag / ProjectileClass must fail validation.
		ASSERT_THAT(IsFalse(Def->ValidateDefinition(Error)));
		ASSERT_THAT(IsFalse(Error.IsEmpty()));

		Def->SlotTag = TAG_NGSlotAction;
		Def->FireInterval = 0.1f;
		Def->Damage = 25.f;
		Def->MuzzleSpeed = 60000.f;
		Def->PelletsPerShot = 1;
		Def->SpreadDegrees = 0.f;

		// Still invalid without ProjectileClass, verifying projectile contract enforcement.
		Error.Reset();
		ASSERT_THAT(IsFalse(Def->ValidateDefinition(Error)));
	}

	TEST_METHOD(FireCooldown_BlocksImmediateReactivation_AndPersistsAcrossSlotTransfer)
	{
		UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent();
		ASSERT_THAT(IsNotNull(ASC));

		// Cooldown gate must initially be open.
		ASSERT_THAT(IsTrue(GetDefault<UNGFireAbility>()->CheckCooldown({}, ASC->AbilityActorInfo.Get())));

		const FGameplayEffectSpecHandle CooldownSpec = ASC->MakeOutgoingSpec(
			UNGFireCooldownEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
		ASSERT_THAT(IsTrue(CooldownSpec.IsValid()));
		CooldownSpec.Data->SetDuration(0.5f, true);
		const FActiveGameplayEffectHandle ActiveHandle = ASC->ApplyGameplayEffectSpecToSelf(*CooldownSpec.Data);
		ASSERT_THAT(IsTrue(ActiveHandle.IsValid()));

		// Immediate reactivation must be blocked while cooldown is active.
		ASSERT_THAT(IsFalse(GetDefault<UNGFireAbility>()->CheckCooldown({}, ASC->AbilityActorInfo.Get())));

		// Moving a starter weapon to Storage and back must not clear PlayerState's fire cooldown.
		if (PS->Inventory && PS->Inventory->GetSlotCount() > 0)
		{
			for (int32 Ordinal = 0; ; ++Ordinal)
			{
				const int32 ActionSlot = PS->Inventory->FindSlotByTag(TAG_NGSlotAction, Ordinal);
				if (ActionSlot == INDEX_NONE)
				{
					break;
				}
				if (UNGInventoryItemInstance* Item = PS->Inventory->GetItemAtSlot(ActionSlot))
				{
					const int32 StorageSlot = PS->Inventory->FindFirstAvailableSlot(Item->GetItemDef(), 1, TAG_NGSlotStorage);
					if (StorageSlot != INDEX_NONE)
					{
						ASSERT_THAT(IsTrue(PS->Inventory->MoveEquipmentItemOnServer(Item, StorageSlot)));
						ASSERT_THAT(IsTrue(PS->Inventory->MoveEquipmentItemOnServer(Item, ActionSlot)));
						break;
					}
				}
			}
		}

		ASSERT_THAT(IsFalse(GetDefault<UNGFireAbility>()->CheckCooldown({}, ASC->AbilityActorInfo.Get())));
	}

	TEST_METHOD(CombatComponent_IsAiming_TracksWeaponAimingTag)
	{
		UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent();
		ASSERT_THAT(IsNotNull(ASC));
		ASSERT_THAT(IsNotNull(Pawn->Combat.Get()));

		ASSERT_THAT(IsFalse(Pawn->Combat->IsAiming()));

		ASC->AddLooseGameplayTag(TAG_NGWeaponAiming);
		ASSERT_THAT(IsTrue(Pawn->Combat->IsAiming()));

		ASC->RemoveLooseGameplayTag(TAG_NGWeaponAiming);
		ASSERT_THAT(IsFalse(Pawn->Combat->IsAiming()));
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
