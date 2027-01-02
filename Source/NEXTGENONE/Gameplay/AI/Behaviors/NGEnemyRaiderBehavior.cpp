#include "Gameplay/AI/Behaviors/NGEnemyRaiderBehavior.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "Character/ALSBaseCharacter.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Gameplay/AI/Memory/NGAIMemoryComponent.h"
#include "Gameplay/AI/NGAIController.h"
#include "Gameplay/AI/NGAIEvents.h"
#include "Gameplay/AI/NGBotCharacter.h"
#include "Gameplay/AI/States/NGAIAbilityState.h"
#include "Gameplay/AI/States/NGAIEquipItemState.h"
#include "Gameplay/AI/States/NGAIFireBurstState.h"
#include "Gameplay/AI/States/NGAIJetpackMoveState.h"
#include "Gameplay/AI/States/NGAIMoveState.h"
#include "Gameplay/Combat/NGCombat.h"
#include "Gameplay/Combat/NGWeaponActor.h"
#include "Gameplay/Equipment/NGEquipmentComponent.h"
#include "Gameplay/Equipment/NGJetpackDefinition.h"
#include "Gameplay/Inventory/NGPlayerInventoryManagerComponent.h"
#include "Gameplay/Space/NGPlanetNavComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "Inventory/NGInventoryItemInstance.h"
#include "NavigationSystem.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Factories/BlueprintFactory.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#endif

using namespace NGEnemyRaiderGraph;

void UNGEnemyRaiderBehavior::BuildGraph()
{
	// Lane 1: Agile Locomotion (Patrol, Sprint Rush, Flank Strafe, Dash/Roll Dodge, Forward Jetpack Leap)
	AddLane(LaneLocomotion)
		.SetInitialState(StatePatrol)
		.AddActionState<UNGAIMoveState>(StatePatrol, [](UNGAIMoveState& Move, ANGAIController&)
		{
			Move.DestinationType = ENGAIMoveDestination::Point;
			Move.bRelativeToPawn = false;
			Move.Destination = FVector::ZeroVector;
			Move.AcceptanceRadius = 110.f;
			Move.ActionTimeout = 10.f;
		})
		.AddActionState<UNGAIMoveState>(StateRushTarget, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ApplySprintGait(bSprintInCombat);
			Move.DestinationType = ENGAIMoveDestination::LastKnownTarget;
			Move.AcceptanceRadius = FMath::Max(160.f, PreferredMinRange * 0.7f);
			Move.ActionTimeout = 5.5f;
		})
		.AddActionState<UNGAIMoveState>(StateFlankStrafe, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ApplySprintGait(bSprintInCombat);
			Move.DestinationType = ENGAIMoveDestination::Point;
			Move.bRelativeToPawn = false;
			Move.Destination = PendingFlankPoint;
			Move.AcceptanceRadius = 95.f;
			Move.ActionTimeout = 4.2f;
		})
		.AddActionState<UNGAIAbilityState>(StateDodgeDash, [this](UNGAIAbilityState& Ability, ANGAIController&)
		{
			ApplyLateralDodgeInput();
			Ability.InputTag = TAG_NGInputDash;
			Ability.HoldDuration = 0.15f;
			Ability.ActionTimeout = 1.6f;
		})
		.AddActionState<UNGAIAbilityState>(StateDodgeRoll, [this](UNGAIAbilityState& Ability, ANGAIController&)
		{
			ApplyLateralDodgeInput();
			Ability.InputTag = TAG_NGInputRoll;
			Ability.HoldDuration = 0.15f;
			Ability.ActionTimeout = 1.8f;
		})
		.AddActionState<UNGAIEquipItemState>(StateEquipJetpack, [this](UNGAIEquipItemState& Equip, ANGAIController& Controller)
		{
			Equip.ItemClass = ResolveJetpackItemClass(Controller);
			Equip.ActionTimeout = 3.5f;
		})
		.AddActionState<UNGAIJetpackMoveState>(StateJetpackLeap, [this](UNGAIJetpackMoveState& Flight, ANGAIController&)
		{
			ApplySprintGait(bSprintInCombat);
			Flight.Destination = PendingJetpackDestination;
			Flight.ThrustDuration = Rng.FRandRange(0.55f, 0.80f);
			Flight.ThrustScale = Rng.FRandRange(0.58f, 0.74f);
			Flight.AcceptanceRadius = 160.f;
			Flight.SteeringAirControl = 0.98f;
			Flight.ActionTimeout = 7.f;
		})
		.AddWaitState(StateMoveCooldown, 0.2f, NGAIEvents::Succeeded)

		.AddTransition(StatePatrol, NGAIEvents::Succeeded, StateMoveCooldown)
		.AddTransition(StatePatrol, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StatePatrol, EvRush, StateRushTarget)
		.AddTransition(StatePatrol, EvFlank, StateFlankStrafe)
		.AddTransition(StatePatrol, EvDodgeDash, StateDodgeDash)
		.AddTransition(StatePatrol, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StatePatrol, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StatePatrol, EvJetpackLeap, StateJetpackLeap)

		.AddTransition(StateRushTarget, NGAIEvents::Succeeded, StateMoveCooldown)
		.AddTransition(StateRushTarget, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateRushTarget, EvFlank, StateFlankStrafe)
		.AddTransition(StateRushTarget, EvDodgeDash, StateDodgeDash)
		.AddTransition(StateRushTarget, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StateRushTarget, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateRushTarget, EvJetpackLeap, StateJetpackLeap)
		.AddTransition(StateRushTarget, EvTargetLost, StatePatrol)

		.AddTransition(StateFlankStrafe, NGAIEvents::Succeeded, StateMoveCooldown)
		.AddTransition(StateFlankStrafe, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateFlankStrafe, EvDodgeDash, StateDodgeDash)
		.AddTransition(StateFlankStrafe, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StateFlankStrafe, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateFlankStrafe, EvJetpackLeap, StateJetpackLeap)
		.AddTransition(StateFlankStrafe, EvTargetLost, StatePatrol)

		.AddTransition(StateDodgeDash, NGAIEvents::Succeeded, StateMoveCooldown)
		.AddTransition(StateDodgeDash, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateDodgeRoll, NGAIEvents::Succeeded, StateMoveCooldown)
		.AddTransition(StateDodgeRoll, NGAIEvents::Failed, StateMoveCooldown)

		.AddTransition(StateEquipJetpack, NGAIEvents::Succeeded, StateJetpackLeap)
		.AddTransition(StateEquipJetpack, NGAIEvents::Failed, StateMoveCooldown)

		.AddTransition(StateJetpackLeap, NGAIEvents::Succeeded, StateMoveCooldown)
		.AddTransition(StateJetpackLeap, NGAIEvents::Failed, StateMoveCooldown)

		.AddTransition(StateMoveCooldown, NGAIEvents::Succeeded, StatePatrol)
		.AddTransition(StateMoveCooldown, EvRush, StateRushTarget)
		.AddTransition(StateMoveCooldown, EvFlank, StateFlankStrafe)
		.AddTransition(StateMoveCooldown, EvDodgeDash, StateDodgeDash)
		.AddTransition(StateMoveCooldown, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StateMoveCooldown, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateMoveCooldown, EvJetpackLeap, StateJetpackLeap);

	// Lane 2: Aggressive Combat (Auto-equip weapon, fire bursts, reload)
	AddLane(LaneCombat)
		.SetInitialState(StateCombatIdle)
		.AddState(StateCombatIdle)
		.AddActionState<UNGAIEquipItemState>(StateEquipWeapon, [this](UNGAIEquipItemState& Equip, ANGAIController& Controller)
		{
			Equip.ItemClass = ResolveWeaponItemClass(Controller);
			Equip.ActionTimeout = 3.5f;
		})
		.AddActionState<UNGAIFireBurstState>(StateFireBurst, [this](UNGAIFireBurstState& Fire, ANGAIController&)
		{
			Fire.BurstDuration = FMath::Max(0.25f, BurstDuration * Rng.FRandRange(0.75f, 1.3f));
			Fire.ActionTimeout = FMath::Max(Fire.BurstDuration + 2.f, 4.f);
		})
		.AddActionState<UNGAIAbilityState>(StateReload, [](UNGAIAbilityState& Ability, ANGAIController&)
		{
			Ability.InputTag = TAG_NGReloadInput;
			Ability.HoldDuration = 0.2f;
			Ability.ActionTimeout = 4.5f;
		})
		.AddState(StateFireCooldown,
			[this](FNGAIGraphLaneContext& Ctx)
			{
				const float Delay = FMath::Max(0.08f, BurstCooldown * Rng.FRandRange(0.65f, 1.35f));
				if (UWorld* World = GetWorld())
				{
					const FName Lane = Ctx.LaneName;
					const FName State = Ctx.StateName;
					const uint64 Serial = Ctx.StateRunSerial;
					World->GetTimerManager().SetTimer(
						FireCooldownTimer,
						FTimerDelegate::CreateWeakLambda(this, [this, Lane, State, Serial]()
						{
							if (IsLaneStateActive(Lane, State, Serial))
							{
								PostEvent(Lane, NGAIEvents::Succeeded);
							}
						}),
						Delay,
						false);
				}
				else
				{
					Ctx.PostEvent(NGAIEvents::Succeeded);
				}
			},
			nullptr,
			[this](FNGAIGraphLaneContext&, FName)
			{
				if (UWorld* World = GetWorld())
				{
					World->GetTimerManager().ClearTimer(FireCooldownTimer);
				}
			})

		.AddTransition(StateCombatIdle, EvNeedEquip, StateEquipWeapon)
		.AddTransition(StateCombatIdle, EvNeedReload, StateReload)
		.AddTransition(StateCombatIdle, EvEngageTarget, StateFireBurst)
		.AddTransition(StateEquipWeapon, NGAIEvents::Succeeded, StateCombatIdle)
		.AddTransition(StateEquipWeapon, NGAIEvents::Failed, StateFireCooldown)
		.AddTransition(StateFireBurst, NGAIEvents::Succeeded, StateFireCooldown)
		.AddTransition(StateFireBurst, NGAIEvents::Failed, StateFireCooldown)
		.AddTransition(StateFireBurst, EvTargetLost, StateFireCooldown)
		.AddTransition(StateReload, NGAIEvents::Succeeded, StateFireCooldown)
		.AddTransition(StateReload, NGAIEvents::Failed, StateFireCooldown)
		.AddTransition(StateFireCooldown, NGAIEvents::Succeeded, StateCombatIdle);
}

void UNGEnemyRaiderBehavior::OnGraphStarted()
{
	Super::OnGraphStarted();
	ANGAIController* Controller = GetController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	Rng.Initialize(static_cast<int32>(GetUniqueID() ^ (Pawn ? Pawn->GetUniqueID() * 2654435761u : 4242u)));
	StrafeSign = Rng.FRand() < 0.5f ? -1.f : 1.f;
	bWantsReactiveDodge = false;
	bAppliedSprint = false;

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	NextDodgeTime = Now + Rng.FRandRange(0.4f, 1.2f);
	NextJetpackTime = Now + Rng.FRandRange(0.6f, 1.8f);
	NextFlankTime = Now + Rng.FRandRange(0.3f, 0.9f);

	if (Controller)
	{
		if (UNGAIMemoryComponent* Memory = Controller->GetMemory())
		{
			ObservedMemory = Memory;
			MemoryUpdatedHandle = Memory->OnMemoryUpdated.AddUObject(this, &ThisClass::EvaluateTactics);
		}
		if (UNGAbilitySystemComponent* ASC = Controller->GetReadyAbilitySystem(Pawn))
		{
			ObservedASC = ASC;
			HealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetHealthAttribute())
				.AddUObject(this, &ThisClass::OnVitalChanged);
			ShieldChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetShieldAttribute())
				.AddUObject(this, &ThisClass::OnVitalChanged);
		}
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BrainEvaluateTimer, this, &ThisClass::EvaluateTactics,
			FMath::Max(0.05f, BrainEvaluateInterval), true);
	}
	EvaluateTactics();
}

void UNGEnemyRaiderBehavior::OnGraphStopped()
{
	ApplySprintGait(false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BrainEvaluateTimer);
		World->GetTimerManager().ClearTimer(FireCooldownTimer);
	}
	if (UNGAIMemoryComponent* Memory = ObservedMemory.Get())
	{
		Memory->OnMemoryUpdated.Remove(MemoryUpdatedHandle);
	}
	if (UNGAbilitySystemComponent* ASC = ObservedASC.Get())
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetHealthAttribute()).Remove(HealthChangedHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetShieldAttribute()).Remove(ShieldChangedHandle);
	}
	if (bOwnsCombatFocus)
	{
		if (ANGAIController* Controller = GetController())
		{
			Controller->ClearFocus(EAIFocusPriority::Gameplay);
		}
		bOwnsCombatFocus = false;
	}
	ObservedMemory.Reset();
	ObservedASC.Reset();
	MemoryUpdatedHandle.Reset();
	HealthChangedHandle.Reset();
	ShieldChangedHandle.Reset();
	Super::OnGraphStopped();
}

void UNGEnemyRaiderBehavior::OnVitalChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue >= Data.OldValue - 0.5f) return;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	LastDamageTime = Now;
	bWantsReactiveDodge = true;
	if (Rng.FRand() < 0.65f) StrafeSign = -StrafeSign;
	EvaluateTactics();
}

void UNGEnemyRaiderBehavior::ApplySprintGait(bool bSprint)
{
	ANGAIController* Controller = GetController();
	auto* ALSCharacter = Controller ? Cast<AALSBaseCharacter>(Controller->GetPawn()) : nullptr;
	if (!ALSCharacter) return;
	if (bSprint)
	{
		ALSCharacter->SetDesiredGait(EALSGait::Sprinting);
		bAppliedSprint = true;
	}
	else if (bAppliedSprint)
	{
		ALSCharacter->SetDesiredGait(EALSGait::Running);
		bAppliedSprint = false;
	}
}

void UNGEnemyRaiderBehavior::ApplyLateralDodgeInput()
{
	ANGAIController* Controller = GetController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn) return;
	const UNGAIMemoryComponent* Memory = Controller->GetMemory();
	const FNGTargetMemory* Target = Memory ? Memory->GetTarget() : nullptr;
	const AActor* TargetActor = Target ? Target->Actor.Get() : nullptr;
	FVector Up = FVector::UpVector;
	if (const auto* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
	{
		Up = -Movement->GetGravityDirection();
	}
	const FVector ToTarget = TargetActor
		? FVector::VectorPlaneProject(TargetActor->GetActorLocation() - Pawn->GetActorLocation(), Up).GetSafeNormal()
		: Pawn->GetActorForwardVector();
	const FVector Right = FVector::CrossProduct(Up, ToTarget).GetSafeNormal();
	const FVector DodgeDir = (Right * StrafeSign + ToTarget * Rng.FRandRange(-0.25f, 0.35f)).GetSafeNormal();
	if (!DodgeDir.IsNearlyZero())
	{
		Pawn->AddMovementInput(DodgeDir, 1.f);
	}
	StrafeSign = -StrafeSign;
}

bool UNGEnemyRaiderBehavior::ProjectNavPoint(const APawn& Pawn, const FVector& Candidate, FVector& OutProjected) const
{
	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(Pawn.GetActorLocation()))
			{
				FVector Normal;
				return PlanetNav->ProjectPoint(Candidate, OutProjected, Normal, 2);
			}
		}
		if (const auto* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			FNavLocation NavLoc;
			if (NavSys->ProjectPointToNavigation(Candidate, NavLoc, FVector(220.f, 220.f, 400.f)))
			{
				OutProjected = NavLoc.Location;
				return true;
			}
		}
	}
	return false;
}

bool UNGEnemyRaiderBehavior::ComputeFlankPoint(const APawn& Pawn, const FVector& TargetLoc, FVector& OutPoint)
{
	const FVector MyLoc = Pawn.GetActorLocation();
	FVector Up = FVector::UpVector;
	if (const auto* Movement = Pawn.FindComponentByClass<UCharacterMovementComponent>())
	{
		Up = -Movement->GetGravityDirection();
	}
	const FVector ToTarget = FVector::VectorPlaneProject(TargetLoc - MyLoc, Up);
	const double Dist = ToTarget.Size();
	if (Dist < 50.0) return false;
	const FVector Forward = ToTarget / Dist;
	const FVector Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();
	const float StepDist = Rng.FRandRange(380.f, 760.f);
	const float ForwardBias = Dist > PreferredMaxRange ? 0.45f : (Dist < PreferredMinRange ? -0.45f : 0.1f);
	const float Sides[] = { StrafeSign, -StrafeSign };
	for (float Side : Sides)
	{
		const FVector Dir = (Right * Side + Forward * ForwardBias).GetSafeNormal();
		FVector Projected;
		if (ProjectNavPoint(Pawn, MyLoc + Dir * StepDist, Projected) && FVector::Dist(MyLoc, Projected) >= 220.f)
		{
			if (Rng.FRand() < 0.4f) StrafeSign = -StrafeSign;
			OutPoint = Projected;
			return true;
		}
	}
	return false;
}

bool UNGEnemyRaiderBehavior::ComputeJetpackDestination(const APawn& Pawn, const FVector& TargetLoc, bool bFlankLeap, FVector& OutLanding)
{
	const FVector MyLoc = Pawn.GetActorLocation();
	FVector Up = FVector::UpVector;
	if (const auto* Movement = Pawn.FindComponentByClass<UCharacterMovementComponent>())
	{
		Up = -Movement->GetGravityDirection();
	}
	const FVector ToTarget = FVector::VectorPlaneProject(TargetLoc - MyLoc, Up);
	const double Dist = ToTarget.Size();
	if (Dist < 100.0) return false;
	const FVector Forward = ToTarget / Dist;
	const FVector Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();

	if (!bFlankLeap && Dist >= 1150.0)
	{
		const double JumpDist = FMath::Clamp(Dist - 350.0, 1080.0, 3600.0);
		const float SideOffset = StrafeSign * Rng.FRandRange(160.f, 360.f);
		FVector Projected;
		if (ProjectNavPoint(Pawn, MyLoc + Forward * JumpDist + Right * SideOffset, Projected)
			&& FVector::Dist(MyLoc, Projected) >= 1050.f)
		{
			OutLanding = Projected;
			return true;
		}
	}

	const float JumpDist = Rng.FRandRange(1150.f, 1850.f);
	const float Angles[] = { StrafeSign * 50.f, -StrafeSign * 50.f, StrafeSign * 85.f, -StrafeSign * 85.f };
	for (float Deg : Angles)
	{
		const float Rad = FMath::DegreesToRadians(Deg);
		const FVector Dir = (Forward * FMath::Cos(Rad) + Right * FMath::Sin(Rad)).GetSafeNormal();
		FVector Projected;
		if (ProjectNavPoint(Pawn, MyLoc + Dir * JumpDist, Projected) && FVector::Dist(MyLoc, Projected) >= 1050.f)
		{
			StrafeSign = -StrafeSign;
			OutLanding = Projected;
			return true;
		}
	}
	return false;
}

TSubclassOf<UNGInventoryItemDefinition> UNGEnemyRaiderBehavior::ResolveWeaponItemClass(const ANGAIController& Controller) const
{
	if (WeaponItemClass) return WeaponItemClass;
	const APawn* Pawn = Controller.GetPawn();
	const UNGAbilitySystemComponent* ASC = Controller.GetReadyAbilitySystem(Pawn);
	const AActor* ASCOwner = ASC ? ASC->GetOwnerActor() : nullptr;
	const auto* Inventory = ASCOwner ? ASCOwner->FindComponentByClass<UNGPlayerInventoryManagerComponent>() : nullptr;
	if (!Inventory) return nullptr;
	for (int32 SlotIdx = 0; SlotIdx < Inventory->GetSlotCount(); ++SlotIdx)
	{
		const UNGInventoryItemInstance* Item = Inventory->GetItemAtSlot(SlotIdx);
		const TSubclassOf<UNGInventoryItemDefinition> ItemDefClass = Item ? Item->GetItemDef() : nullptr;
		const UNGInventoryItemDefinition* ItemDef = ItemDefClass ? ItemDefClass.GetDefaultObject() : nullptr;
		if (ItemDef && UNGCombatComponent::GetWeaponDefinition(ItemDef) != nullptr) return ItemDefClass;
	}
	return nullptr;
}

TSubclassOf<UNGInventoryItemDefinition> UNGEnemyRaiderBehavior::ResolveJetpackItemClass(const ANGAIController& Controller) const
{
	if (JetpackItemClass) return JetpackItemClass;
	const APawn* Pawn = Controller.GetPawn();
	const UNGAbilitySystemComponent* ASC = Controller.GetReadyAbilitySystem(Pawn);
	const AActor* ASCOwner = ASC ? ASC->GetOwnerActor() : nullptr;
	const auto* Inventory = ASCOwner ? ASCOwner->FindComponentByClass<UNGPlayerInventoryManagerComponent>() : nullptr;
	if (!Inventory) return nullptr;
	for (int32 SlotIdx = 0; SlotIdx < Inventory->GetSlotCount(); ++SlotIdx)
	{
		const UNGInventoryItemInstance* Item = Inventory->GetItemAtSlot(SlotIdx);
		const TSubclassOf<UNGInventoryItemDefinition> ItemDefClass = Item ? Item->GetItemDef() : nullptr;
		const UNGInventoryItemDefinition* ItemDef = ItemDefClass ? ItemDefClass.GetDefaultObject() : nullptr;
		if (ItemDef && Cast<UNGJetpackDefinition>(ItemDef->GetEquipmentDefinition()) != nullptr) return ItemDefClass;
	}
	return nullptr;
}

void UNGEnemyRaiderBehavior::EvaluateTactics()
{
	ANGAIController* Controller = GetController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Controller || !Pawn || !IsGraphRunning()) return;

	const UNGAIMemoryComponent* Memory = Controller->GetMemory();
	const UNGAbilitySystemComponent* ASC = Controller->GetReadyAbilitySystem(Pawn);
	const UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>();
	const bool bOnGround = !Movement || Movement->IsMovingOnGround();
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	const FVector MyLoc = Pawn->GetActorLocation();

	const FNGTargetMemory* Target = Memory ? Memory->GetTarget() : nullptr;
	const AActor* TargetActor = Target ? Target->Actor.Get() : nullptr;
	const bool bHasTarget = Target && IsValid(TargetActor);
	const bool bCanSeeTarget = bHasTarget && Target->bVisible;
	const FVector TargetLoc = bHasTarget ? Target->GetKnownLocation() : FVector::ZeroVector;
	const double TargetDist = bHasTarget ? FVector::Dist(MyLoc, TargetLoc) : 0.;

	if (bHasTarget)
	{
		if (bCanSeeTarget)
		{
			Controller->SetFocus(const_cast<AActor*>(TargetActor), EAIFocusPriority::Gameplay);
		}
		else
		{
			Controller->SetFocalPoint(TargetLoc, EAIFocusPriority::Gameplay);
		}
		bOwnsCombatFocus = true;
	}
	else if (bOwnsCombatFocus)
	{
		Controller->ClearFocus(EAIFocusPriority::Gameplay);
		bOwnsCombatFocus = false;
	}

	// --- Combat Lane ---
	const UNGCombatComponent* Combat = Pawn->FindComponentByClass<UNGCombatComponent>();
	const UNGEquipmentComponent* Equipment = Pawn->FindComponentByClass<UNGEquipmentComponent>();
	const UNGEquipmentInstance* Weapon = Combat ? Combat->GetWeaponInstance() : nullptr;
	const ANGWeaponActor* WeaponActor = Combat ? Combat->GetWeaponActor() : nullptr;
	const UNGWeaponDefinition* WeaponDef = WeaponActor ? WeaponActor->GetDefinition() : nullptr;
	const bool bHasWeapon = Weapon && Equipment && Equipment->IsCurrent(Weapon) && WeaponActor != nullptr;
	const int32 MagAmmo = WeaponActor ? WeaponActor->GetMagazineAmmo() : (Combat ? Combat->GetMagazineAmmo() : 0);
	const bool bHasReserveAmmo = WeaponDef
		? (Combat && Combat->HasAvailableReserveAmmo(*WeaponDef))
		: (Combat && Combat->GetReserveAmmo() > 0);

	const FName CombatState = GetActiveState(LaneCombat);
	if (CombatState == StateCombatIdle)
	{
		if (!bHasWeapon && ResolveWeaponItemClass(*Controller) != nullptr)
		{
			PostEvent(LaneCombat, EvNeedEquip);
		}
		else if (bHasWeapon)
		{
			if (MagAmmo <= 0 && bHasReserveAmmo)
			{
				PostEvent(LaneCombat, EvNeedReload);
			}
			else if (bCanSeeTarget && MagAmmo > 0 && TargetDist <= EngageRange)
			{
				const FVector ShotOrigin = WeaponActor ? WeaponActor->GetShotOrigin() : Pawn->GetPawnViewLocation();
				if (UNGAIFireBurstState::HasClearShot(*Pawn, *TargetActor, Target->LastSeenLocation, ShotOrigin))
				{
					PostEvent(LaneCombat, EvEngageTarget);
				}
			}
		}
	}
	else if (CombatState == StateFireBurst && !bCanSeeTarget)
	{
		PostEvent(LaneCombat, EvTargetLost);
	}

	// --- Locomotion Lane ---
	const FName MoveState = GetActiveState(LaneLocomotion);
	const bool bJetpackActive = ASC && ASC->HasMatchingGameplayTag(TAG_NGJetpackActive);
	const bool bJetpackEquipped = ASC && ASC->HasMatchingGameplayTag(TAG_NGJetpackEquipped);
	const bool bDodging = MoveState == StateDodgeDash || MoveState == StateDodgeRoll
		|| (ASC && (ASC->HasMatchingGameplayTag(TAG_NGDashActive) || ASC->HasMatchingGameplayTag(TAG_NGRollActive)));

	if (bJetpackActive || MoveState == StateJetpackLeap || MoveState == StateEquipJetpack || bDodging) return;

	if (!bHasTarget)
	{
		ApplySprintGait(false);
		if (MoveState == StateRushTarget || MoveState == StateFlankStrafe)
		{
			PostEvent(LaneLocomotion, EvTargetLost);
		}
		LastDiagnostic = TEXT("Patrol");
		return;
	}

	ApplySprintGait(bSprintInCombat);

	// 1. Reactive or tactical Dodge (Dash / Roll)
	const bool bCanDodge = bOnGround && Now >= NextDodgeTime;
	const bool bRecentlyHit = (Now - LastDamageTime) <= 1.25;
	if (bCanDodge && (bWantsReactiveDodge || (bCanSeeTarget && (TargetDist < PreferredMinRange || bRecentlyHit))))
	{
		bWantsReactiveDodge = false;
		NextDodgeTime = Now + FMath::Max(1.0f, DodgeCooldown * Rng.FRandRange(0.75f, 1.3f));
		const bool bDashOnCooldown = ASC && ASC->HasMatchingGameplayTag(TAG_NGDashCooldown);
		const bool bUseDash = !bDashOnCooldown && (Rng.FRand() < 0.65f);
		LastDiagnostic = bUseDash ? TEXT("Dodge:Dash") : TEXT("Dodge:Roll");
		PostEvent(LaneLocomotion, bUseDash ? EvDodgeDash : EvDodgeRoll);
		return;
	}

	// 2. Forward Jetpack Boost (close big gap or aerial flank)
	const bool bCanJetpack = bOnGround && Now >= NextJetpackTime
		&& (bJetpackEquipped || ResolveJetpackItemClass(*Controller) != nullptr);
	if (bCanJetpack && (TargetDist > 1150.0 || bRecentlyHit || Rng.FRand() < 0.25f))
	{
		const bool bFlankLeap = TargetDist <= 1350.0 || bRecentlyHit;
		FVector Landing;
		if (ComputeJetpackDestination(*Pawn, TargetLoc, bFlankLeap, Landing))
		{
			PendingJetpackDestination = Landing;
			NextJetpackTime = Now + FMath::Max(2.0f, JetpackCooldown * Rng.FRandRange(0.8f, 1.35f));
			LastDiagnostic = bFlankLeap ? TEXT("Jetpack:Flank") : TEXT("Jetpack:CloseGap");
			PostEvent(LaneLocomotion, bJetpackEquipped ? EvJetpackLeap : EvJetpackEquip);
			return;
		}
	}

	// 3. Aggressive Flank Strafe at mid-range, or Sprint Rush when far / out of LOS
	if (MoveState == StatePatrol || MoveState == StateMoveCooldown || (MoveState == StateRushTarget && Now >= NextFlankTime && TargetDist <= PreferredMaxRange))
	{
		if (bCanSeeTarget && TargetDist <= PreferredMaxRange && Now >= NextFlankTime)
		{
			FVector FlankPoint;
			if (ComputeFlankPoint(*Pawn, TargetLoc, FlankPoint))
			{
				PendingFlankPoint = FlankPoint;
				NextFlankTime = Now + Rng.FRandRange(1.6f, 2.8f);
				LastDiagnostic = TEXT("FlankStrafe");
				PostEvent(LaneLocomotion, EvFlank);
				return;
			}
		}
		if (MoveState != StateRushTarget)
		{
			LastDiagnostic = TEXT("SprintRush");
			PostEvent(LaneLocomotion, EvRush);
		}
	}
}

FString UNGEnemyRaiderBehavior::GetGraphDebugSummary() const
{
	FString Base = Super::GetGraphDebugSummary();
	if (!LastDiagnostic.IsEmpty()) Base += TEXT(" | ") + LastDiagnostic;
	return Base;
}

#if WITH_EDITOR
bool UNGEnemyRaiderBehavior::CreateOrUpdateBehaviorBlueprint(const FString& AssetPath)
{
	const FString PackagePath = AssetPath;
	const FString AssetName = FPackageName::GetShortName(PackagePath);
	const FString FolderPath = FPackageName::GetLongPackagePath(PackagePath);

	UBlueprint* BP = LoadObject<UBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName));
	if (!BP)
	{
		auto* Factory = NewObject<UBlueprintFactory>();
		Factory->ParentClass = UNGEnemyRaiderBehavior::StaticClass();
		FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
		BP = Cast<UBlueprint>(AssetTools.Get().CreateAsset(AssetName, FolderPath, UBlueprint::StaticClass(), Factory));
	}
	if (!BP) return false;

	FKismetEditorUtilities::CompileBlueprint(BP);
	BP->MarkPackageDirty();

	UPackage* Package = BP->GetOutermost();
	FAssetRegistryModule::AssetCreated(BP);
	const FString PackageFilename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	return UPackage::SavePackage(Package, BP, *PackageFilename, SaveArgs);
}
#endif
