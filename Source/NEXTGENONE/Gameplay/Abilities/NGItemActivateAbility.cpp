#include "Gameplay/Abilities/NGItemActivateAbility.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Gameplay/Inventory/NGPlayerInventoryManagerComponent.h"
#include "Gameplay/Player/NGPlayerContext.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Character/NGRobotPowerComponent.h"
#include "Gameplay/Equipment/NGEquipmentComponent.h"
#include "Gameplay/Interaction/NGItemPickup.h"
#include "Gameplay/Equipment/NGEquipmentDefinition.h"
#include "Gameplay/Equipment/NGEquipmentInstance.h"
#include "Inventory/NGInventoryItemInstance.h"
#include "AbilitySystem/NGAbilitySystem.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"


UNGItemActivateAbility::UNGItemActivateAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
    ActivationBlockedTags.AddTag(TAG_NGDead);
    ActivationBlockedTags.AddTag(TAG_NGActivatingItem);
    ActivationOwnedTags.AddTag(TAG_NGActivatingItem);
    FGameplayTagContainer ItemAbilityTags; ItemAbilityTags.AddTag(TAG_NGItemActivateAbility); SetAssetTags(ItemAbilityTags);
}

UNGInventoryItemInstance* UNGItemActivateAbility::GetAssociatedItem() const
{
    return Cast<UNGInventoryItemInstance>(GetSourceObject(CurrentSpecHandle, CurrentActorInfo));
}
UNGPlayerInventoryManagerComponent* UNGItemActivateAbility::GetInventory() const
{
    auto* ASC = CurrentActorInfo ? CurrentActorInfo->AbilitySystemComponent.Get() : nullptr;
    auto* Owner = ASC ? ASC->GetOwnerActor() : nullptr;
    return Owner ? Owner->FindComponentByClass<UNGPlayerInventoryManagerComponent>() : nullptr;
}
bool UNGItemActivateAbility::HasCurrentItem() const
{
    auto* Item = GetAssociatedItem();
    auto* Inventory = GetInventory();
    const auto* Pawn = CurrentActorInfo ? Cast<APawn>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
    return Inventory && IsValid(Item) && Inventory->Contains(Item) && Inventory->GetCount(Item) > 0
        && NGPlayerContext::GetCurrentASC(Pawn, true);
}
bool UNGItemActivateAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
    if (!Info || !Info->IsNetAuthority() || !Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags)) return false;
    auto* Item = Cast<UNGInventoryItemInstance>(GetSourceObject(Handle, Info));
    auto* Owner = Info->OwnerActor.Get();
    auto* Inventory = Owner ? Owner->FindComponentByClass<UNGPlayerInventoryManagerComponent>() : nullptr;
    return IsValid(Item) && Inventory && Inventory->Contains(Item) && Inventory->GetCount(Item) > 0
        && Info->AbilitySystemComponent->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()) > 0.f
        && NGPlayerContext::GetCurrentASC(Cast<APawn>(Info->AvatarActor.Get()), true);
}

UNGActivatingItemEffect::UNGActivatingItemEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    FInheritedTagContainer Tags; Tags.AddTag(TAG_NGActivatingItem);
    auto* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("ActivatingItemTags"));
    GEComponents.Add(TargetTags); TargetTags->SetAndApplyTargetTagChanges(Tags);
}

UNGEquipWeaponItemAbility::UNGEquipWeaponItemAbility()
{
    // Equipment replacement owns its own cancellation. A Back action must not interrupt Hands/ADS,
    // and equipping a weapon must not cancel another installation's active thrust.
    ActivationOwnedTags.RemoveTag(TAG_NGActivatingItem);
	for (const FGameplayTag BlockedTag : {TAG_NGInteractionBlocked.GetTag(), TAG_NGDashActive.GetTag(),
		TAG_NGMantleActive.GetTag(), TAG_NGRollActive.GetTag(), TAG_NGRagdollActive.GetTag()})
		ActivationBlockedTags.AddTag(BlockedTag);
}

void UNGEquipWeaponItemAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	auto* Equipment = Avatar ? Avatar->FindComponentByClass<UNGEquipmentComponent>() : nullptr;
	if (!HasCurrentItem() || !Equipment || !CommitAbility(Handle, Info, Activation))
	{ EndAbility(Handle, Info, Activation, true, true); return; }
	if (!IsActive()) return;
	if (!HasCurrentItem() || Info->AvatarActor.Get() != Avatar)
	{ EndAbility(Handle, Info, Activation, true, true); return; }
	auto* Item = GetAssociatedItem();
	auto* Inventory = GetInventory();
	const auto* Definition = UNGEquipmentComponent::GetDefinition(Item);
	bool bEquipped = false;
	if (Definition)
	{
		const int32 CurrentSlot = Inventory->GetSlotIndex(Item);
		int32 Destination = INDEX_NONE;
		if (Inventory->GetSlotTag(CurrentSlot) == Definition->SlotTag)
		{
			for (int32 I = 0; I < Inventory->GetSlotCount(); ++I)
				if (!Inventory->GetSlotTag(I).MatchesTag(TAG_NGSlotEquipment) && !Inventory->GetItemAtSlot(I)
					&& Inventory->CanPlaceItemAtSlot(Item->GetItemDef(), I)) { Destination = I; break; }
		}
		else Destination = Inventory->FindSlotByTag(Definition->SlotTag, 0);
		if (Destination != INDEX_NONE && Definition->SlotTag == TAG_NGSlotEquipmentWeapon)
		{
			auto* ASC = Info->AbilitySystemComponent.Get();
			if (const auto* EquippedWeapon = Equipment->FindInstance(TAG_NGSlotEquipmentWeapon))
			{
				FGameplayAbilitySpecHandle AimHandle;
				for (const auto& Spec : ASC->GetActivatableAbilities())
				{
					if (Spec.IsActive() && Spec.SourceObject.Get() == EquippedWeapon
						&& Spec.GetDynamicSpecSourceTags().HasTagExact(TAG_NGInputAim))
					{
						AimHandle = Spec.Handle;
						break;
					}
				}
				if (AimHandle.IsValid()) ASC->CancelAbilityHandle(AimHandle);
			}
		}
		if (!IsActive()) return;
		bEquipped = Destination != INDEX_NONE && HasCurrentItem() && Info->AvatarActor.Get() == Avatar
			&& Inventory->GetItemAtSlot(CurrentSlot) == Item && Inventory->MoveEquipmentItemOnServer(Item, Destination);
	}
	if (IsActive()) EndAbility(Handle, Info, Activation, true, !bEquipped);
}
UNGHealingEffect::UNGHealingEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    FGameplayModifierInfo Mod;
    Mod.Attribute = UNGHealthSet::GetHealthAttribute(); Mod.ModifierOp = EGameplayModOp::Additive;
    FSetByCallerFloat Amount; Amount.DataTag = TAG_NGHealingAmount;
    Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(Amount);
    Modifiers.Add(Mod);
}
UNGActivateMedkitAbility::UNGActivateMedkitAbility()
{
    ActivationBlockedTags.AddTag(TAG_NGDashActive); ActivationBlockedTags.AddTag(TAG_NGMantleActive);
    ActivationBlockedTags.AddTag(TAG_NGReloadActive);
    ActivationBlockedTags.AddTag(TAG_NGRollActive); ActivationBlockedTags.AddTag(TAG_NGRagdollActive);
}
bool UNGActivateMedkitAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
    if (!Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags)) return false;
    const auto* Item = Cast<UNGInventoryItemInstance>(GetSourceObject(Handle, Info));
    const auto* Medical = Item ? Item->FindFragmentByClass<UNGInventoryFragment_Medical>() : nullptr;
    const auto* ASC = Info->AbilitySystemComponent.Get();
    const auto* Character = Cast<ANextgenoneCharacter>(Info->AvatarActor.Get());
    const float Health = ASC->GetNumericAttribute(UNGHealthSet::GetHealthAttribute());
    return Medical && FMath::IsFinite(Medical->Healing) && Medical->Healing > 0.f
        && FMath::IsFinite(Medical->ActivationDuration) && Medical->ActivationDuration >= .1f
        && Health > 0.f && Health < ASC->GetNumericAttribute(UNGHealthSet::GetMaxHealthAttribute())
        && (!Character || Character->GetGait() != EALSGait::Sprinting);
}
void UNGActivateMedkitAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (!HasCurrentItem() || !CommitAbility(Handle, Info, Activation))
    { EndAbility(Handle, Info, Activation, true, true); return; }
    const auto* Medical = GetAssociatedItem()->FindFragmentByClass<UNGInventoryFragment_Medical>();
    if (!Medical) { EndAbility(Handle, Info, Activation, true, true); return; }
    HealingAmount = Medical->Healing;
    ActivationASC = Info->AbilitySystemComponent; ActivationAvatar = Info->AvatarActor;
    ActivationInventory = GetInventory(); ActivationSlot = ActivationInventory->GetSlotIndex(GetAssociatedItem());
    ActivationCount = ActivationInventory->GetCount(GetAssociatedItem());
    ActivationEffect = ActivationASC->ApplyGameplayEffectToSelf(GetDefault<UNGActivatingItemEffect>(), 1.f, ActivationASC->MakeEffectContext());
    if (!ActivationEffect.IsValid()) { CancelActivation(); return; }
    HealthHandle = ActivationASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetHealthAttribute()).AddUObject(this, &ThisClass::VitalChanged);
    ShieldHandle = ActivationASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetShieldAttribute()).AddUObject(this, &ThisClass::VitalChanged);
    TagHandle = ActivationASC->RegisterGenericGameplayTagEvent().AddUObject(this, &ThisClass::BlockingTagChanged);
    ActivationInventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::InventoryChanged);
    auto* Task = UAbilityTask_WaitDelay::WaitDelay(this, Medical->ActivationDuration);
    Task->OnFinish.AddDynamic(this, &ThisClass::FinishActivation); Task->ReadyForActivation();
}
void UNGActivateMedkitAbility::CancelActivation()
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
void UNGActivateMedkitAbility::InventoryChanged()
{
    if (!HasCurrentItem() || !ActivationInventory.IsValid() || ActivationInventory->GetSlotIndex(GetAssociatedItem()) != ActivationSlot
        || ActivationInventory->GetCount(GetAssociatedItem()) != ActivationCount) CancelActivation();
}
void UNGActivateMedkitAbility::VitalChanged(const FOnAttributeChangeData& Change)
{
    if (Change.NewValue < Change.OldValue) CancelActivation();
}
void UNGActivateMedkitAbility::BlockingTagChanged(FGameplayTag Tag, int32 Count)
{
    if (Count > 0 && Tag != TAG_NGActivatingItem && ActivationBlockedTags.HasTag(Tag)) CancelActivation();
}
void UNGActivateMedkitAbility::FinishActivation()
{
    auto* ASC = ActivationASC.Get();
    auto* HealingAvatar = ActivationAvatar.Get();
    if (!HasCurrentItem() || !ASC || ASC->GetAvatarActor() != HealingAvatar || !ActivationInventory.IsValid()
        || ActivationInventory->GetSlotIndex(GetAssociatedItem()) != ActivationSlot || ActivationInventory->GetCount(GetAssociatedItem()) != ActivationCount)
    { CancelActivation(); return; }
    const float Health = ASC->GetNumericAttribute(UNGHealthSet::GetHealthAttribute());
    const float MaxHealth = ASC->GetNumericAttribute(UNGHealthSet::GetMaxHealthAttribute());
    if (Health <= 0.f || Health >= MaxHealth || ASC->HasMatchingGameplayTag(TAG_NGDead)) { CancelActivation(); return; }
    auto Context = ASC->MakeEffectContext(); Context.AddSourceObject(HealingAvatar);
    auto Spec = ASC->MakeOutgoingSpec(UNGHealingEffect::StaticClass(), 1.f, Context);
    if (!Spec.IsValid()) { CancelActivation(); return; }
    Spec.Data->SetSetByCallerMagnitude(TAG_NGHealingAmount, FMath::Min(HealingAmount, MaxHealth - Health));
    // Our own successful debit must not be mistaken for an external item loss.
    ActivationInventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::InventoryChanged);
    const bool bActivated = ActivationInventory->ConsumeItem(GetAssociatedItem(), 1, [ASC, Spec]
    {
        ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data);
    });
    // Healing callbacks may end the ability synchronously (for example, project-specific lifecycle code).
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true,
        !bActivated || ASC->GetAvatarActor() != HealingAvatar);
}
void UNGActivateMedkitAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicateEnd, bool bCancelled)
{
    if (!IsEndAbilityValid(Handle, Info)) return;
    if (auto* ASC = ActivationASC.Get())
    {
        ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetHealthAttribute()).Remove(HealthHandle);
        ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetShieldAttribute()).Remove(ShieldHandle);
        ASC->RegisterGenericGameplayTagEvent().Remove(TagHandle);
        if (ActivationEffect.IsValid()) ASC->RemoveActiveGameplayEffect(ActivationEffect);
    }
    if (ActivationInventory.IsValid()) ActivationInventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::InventoryChanged);
    ActivationASC.Reset(); ActivationInventory.Reset(); ActivationAvatar.Reset(); HealthHandle.Reset(); TagHandle.Reset(); ActivationSlot = INDEX_NONE;
    ShieldHandle.Reset();
    ActivationEffect.Invalidate();
    Super::EndAbility(Handle, Info, Activation, bReplicateEnd, bCancelled);
}

void UNGInventoryFragment_Battery::OnInstanceCreated(UNGInventoryItemInstance* Instance) const
{
    if (!Instance || Instance->HasStatTag(TAG_NGBatteryCharge)) return;
    const int32 Charge = FMath::Clamp(FMath::RoundToInt(InitialCharge), 0, FMath::Max(1, FMath::RoundToInt(MaxCharge)));
    if (Charge > 0)
    {
        Instance->AddStatTagStack(TAG_NGBatteryCharge, Charge);
    }
}

float UNGInventoryFragment_Battery::GetBatteryCharge(const UNGInventoryItemInstance* Instance) const
{
    if (!Instance) return 0.f;
    if (Instance->HasStatTag(TAG_NGBatteryCharge))
    {
        return static_cast<float>(Instance->GetStatTagStackCount(TAG_NGBatteryCharge));
    }
    return FMath::Clamp(InitialCharge, 0.f, FMath::Max(1.f, MaxCharge));
}

UNGActivateBatteryAbility::UNGActivateBatteryAbility()
{
    ActivationOwnedTags.RemoveTag(TAG_NGActivatingItem);
}

bool UNGActivateBatteryAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
    if (!Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags)) return false;
    const auto* Item = Cast<UNGInventoryItemInstance>(GetSourceObject(Handle, Info));
    const auto* Fragment = Item ? Item->FindFragmentByClass<UNGInventoryFragment_Battery>() : nullptr;
    const auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
    const auto* Power = Avatar ? Avatar->FindComponentByClass<UNGRobotPowerComponent>() : nullptr;
    if (!Fragment || Fragment->MaxCharge <= 0.f || !Power) return false;
    const float IncomingCharge = Fragment->GetBatteryCharge(Item);
    // Allow installing when no battery is installed, or swapping with a battery that has a different charge level.
    return !Power->HasInstalledBattery() || !FMath::IsNearlyEqual(IncomingCharge, Power->GetEnergy(), 0.5f);
}

void UNGActivateBatteryAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    auto* Item = GetAssociatedItem();
    auto* Inventory = GetInventory();
    auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
    auto* Power = Avatar ? Avatar->FindComponentByClass<UNGRobotPowerComponent>() : nullptr;
    const auto* Fragment = Item ? Item->FindFragmentByClass<UNGInventoryFragment_Battery>() : nullptr;
    if (!HasCurrentItem() || !Inventory || !Power || !Fragment || !CommitAbility(Handle, Info, Activation))
    {
        EndAbility(Handle, Info, Activation, true, true);
        return;
    }

    const TSubclassOf<UNGInventoryItemDefinition> NewClass = Item->GetItemDef();
    const float IncomingCharge = Fragment->GetBatteryCharge(Item);
    const float NewMaxCharge = Fragment->MaxCharge;
    FNGItemState PreviousBattery;
    bool bHadPrevious = false;
    const bool bConsumed = Inventory->ConsumeItem(Item, 1, [Power, NewClass, IncomingCharge, NewMaxCharge, &PreviousBattery, &bHadPrevious]
    {
        bHadPrevious = Power->SwapInstalledBattery(NewClass, IncomingCharge, NewMaxCharge, PreviousBattery);
    });

    if (bConsumed && bHadPrevious && PreviousBattery.ItemClass)
    {
        if (!Inventory->AddItemState(PreviousBattery) && Avatar && Avatar->GetWorld())
        {
            const FTransform DropTransform(Avatar->GetActorQuat(), Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * 80.f);
            if (ANGItemPickup* Drop = Avatar->GetWorld()->SpawnActorDeferred<ANGItemPickup>(
                ANGItemPickup::StaticClass(), DropTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
            {
                Drop->InitializeDroppedState(PreviousBattery);
                Drop->FinishSpawning(DropTransform);
                Drop->PublishDrop();
            }
        }
    }
    EndAbility(Handle, Info, Activation, true, !bConsumed);
}
