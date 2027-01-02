#include "Gameplay/AI/Behaviors/NGSkirmisherEnemyBehavior.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/ALSBaseCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Gameplay/AI/Memory/NGAIMemoryComponent.h"
#include "Gameplay/AI/NGAIController.h"
#include "Gameplay/AI/NGBotCharacter.h"
#include "Gameplay/AI/NGAIEvents.h"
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
#include "Gameplay/Teams/NGTeamComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "Inventory/NGInventoryItemInstance.h"
#include "NavigationSystem.h"

using namespace NGSkirmisherEnemyGraph;

void UNGSkirmisherEnemyBehavior::BuildGraph()
{
	// Lane 1: Locomotion (Patrol + Sprint Flanks + Dodge Roll + Forward Jetpack Assault)
	AddLane(LaneLocomotion)
		.SetInitialState(StateStandby)
		.AddState(StateStandby, [this](FNGAIGraphLaneContext&)
		{
			SetSprintingDesired(false);
		})
		.AddActionState<UNGAIMoveState>(StatePatrol, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			SetSprintingDesired(false);
			Move.DestinationType = ENGAIMoveDestination::Point;
			Move.bRelativeToPawn = false;
			Move.Destination = PendingPatrolDestination;
			Move.AcceptanceRadius = 110.f;
			Move.ActionTimeout = 10.f;
		})
		.AddActionState<UNGAIMoveState>(StateHuntTarget, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			SetSprintingDesired(true);
			Move.DestinationType = ENGAIMoveDestination::LastKnownTarget;
			Move.AcceptanceRadius = 140.f;
			Move.ActionTimeout = 6.f;
		})
		.AddActionState<UNGAIMoveState>(StateSprintFlank, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			SetSprintingDesired(true);
			Move.DestinationType = ENGAIMoveDestination::Point;
			Move.bRelativeToPawn = false;
			Move.Destination = PendingFlankDestination;
			Move.AcceptanceRadius = 95.f;
			Move.ActionTimeout = 5.5f;
		})
		.AddActionState<UNGAIMoveState>(StateReposition, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			SetSprintingDesired(true);
			Move.DestinationType = ENGAIMoveDestination::Reposition;
			Move.MinTargetDistance = PreferredMinRange;
			Move.MaxTargetDistance = PreferredMaxRange;
			Move.MinMoveDistance = 300.f;
			Move.AcceptanceRadius = 90.f;
			Move.ActionTimeout = 5.f;
		})
		.AddActionState<UNGAIAbilityState>(StateDodgeRoll, [this](UNGAIAbilityState& Ability, ANGAIController& Controller)
		{
			ConsecutiveBurstsAtSpot = 0;
			SetSprintingDesired(false);
			if (const APawn* Pawn = Controller.GetPawn())
			{
				ApplyLateralDodgeInput(*Pawn, LastDodgeThreatLocation);
			}
			Ability.InputTag = TAG_NGInputRoll;
			Ability.HoldDuration = 0.15f;
			Ability.ActionTimeout = 2.0f;
		})
		.AddActionState<UNGAIEquipItemState>(StateEquipJetpack, [this](UNGAIEquipItemState& Equip, ANGAIController& Controller)
		{
			SetSprintingDesired(false);
			Equip.ItemClass = ResolveJetpackItemClass(Controller);
			Equip.ActionTimeout = 4.f;
		})
		.AddActionState<UNGAIJetpackMoveState>(StateJetpackAssault, [this](UNGAIJetpackMoveState& Flight, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			SetSprintingDesired(false);
			Flight.Destination = PendingJetpackDestination;
			Flight.ThrustDuration = Rng.FRandRange(0.36f, 0.52f);
			Flight.ThrustScale = Rng.FRandRange(0.88f, 1.02f);
			Flight.AcceptanceRadius = 150.f;
			Flight.SteeringAirControl = 0.95f;
			Flight.ActionTimeout = 7.f;
		})
		.AddWaitState(StateMoveCooldown, 0.25f, NGAIEvents::Succeeded)

		.AddTransition(StateStandby, EvPatrol, StatePatrol)
		.AddTransition(StateStandby, EvHuntTarget, StateHuntTarget)
		.AddTransition(StateStandby, EvSprintFlank, StateSprintFlank)
		.AddTransition(StateStandby, EvReposition, StateReposition)
		.AddTransition(StateStandby, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StateStandby, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateStandby, EvJetpackLeap, StateJetpackAssault)

		.AddTransition(StatePatrol, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StatePatrol, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StatePatrol, EvHuntTarget, StateHuntTarget)
		.AddTransition(StatePatrol, EvSprintFlank, StateSprintFlank)
		.AddTransition(StatePatrol, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StatePatrol, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StatePatrol, EvJetpackLeap, StateJetpackAssault)

		.AddTransition(StateHuntTarget, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateHuntTarget, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateHuntTarget, EvTargetLost, StateStandby)
		.AddTransition(StateHuntTarget, EvSprintFlank, StateSprintFlank)
		.AddTransition(StateHuntTarget, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StateHuntTarget, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateHuntTarget, EvJetpackLeap, StateJetpackAssault)

		.AddTransition(StateSprintFlank, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateSprintFlank, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateSprintFlank, EvTargetLost, StateStandby)
		.AddTransition(StateSprintFlank, EvDodgeRoll, StateDodgeRoll)
		.AddTransition(StateSprintFlank, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateSprintFlank, EvJetpackLeap, StateJetpackAssault)

		.AddTransition(StateReposition, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateReposition, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateReposition, EvTargetLost, StateStandby)
		.AddTransition(StateReposition, EvDodgeRoll, StateDodgeRoll)

		.AddTransition(StateDodgeRoll, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateDodgeRoll, NGAIEvents::Failed, StateStandby)

		.AddTransition(StateEquipJetpack, NGAIEvents::Succeeded, StateJetpackAssault)
		.AddTransition(StateEquipJetpack, NGAIEvents::Failed, StateMoveCooldown)

		.AddTransition(StateJetpackAssault, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateJetpackAssault, NGAIEvents::Failed, StateMoveCooldown)

		.AddTransition(StateMoveCooldown, NGAIEvents::Succeeded, StateStandby);

	// Lane 2: Combat (Auto-equip weapon + aggressive fire bursts + reload)
	AddLane(LaneCombat)
		.SetInitialState(StateCombatIdle)
		.AddState(StateCombatIdle)
		.AddActionState<UNGAIEquipItemState>(StateEquipWeapon, [this](UNGAIEquipItemState& Equip, ANGAIController& Controller)
		{
			SetSprintingDesired(false);
			Equip.ItemClass = ResolveWeaponItemClass(Controller);
			Equip.ActionTimeout = 4.f;
		})
		.AddActionState<UNGAIFireBurstState>(StateFireBurst, [this](UNGAIFireBurstState& Fire, ANGAIController&)
		{
			++ConsecutiveBurstsAtSpot;
			SetSprintingDesired(false);
			Fire.BurstDuration = FMath::Max(0.25f, BurstDuration * Rng.FRandRange(0.75f, 1.3f));
			Fire.ActionTimeout = FMath::Max(Fire.BurstDuration + 2.f, 4.f);
		})
		.AddActionState<UNGAIAbilityState>(StateReload, [](UNGAIAbilityState& Ability, ANGAIController&)
		{
			Ability.InputTag = TAG_NGReloadInput;
			Ability.HoldDuration = 0.2f;
			Ability.ActionTimeout = 5.f;
		})
		.AddState(StateFireCooldown,
			[this](FNGAIGraphLaneContext& Ctx)
			{
				const float Delay = FMath::Max(0.08f, BurstCooldown * Rng.FRandRange(0.7f, 1.35f));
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

void UNGSkirmisherEnemyBehavior::OnGraphStarted()
{
	ANGAIController* Controller = GetController();
	if (!Controller) return;

	const APawn* Pawn = Controller->GetPawn();
	const uint32 Seed = GetUniqueID() ^ (Pawn ? Pawn->GetUniqueID() * 2654435761u : 4242u);
	Rng.Initialize(static_cast<int32>(Seed));
	FlankSideSign = (Rng.RandHelper(2) == 0) ? 1 : -1;
	ConsecutiveBurstsAtSpot = 0;
	LastDamageTime = -10.;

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

	if (UWorld* World = GetWorld())
	{
		const double Now = World->GetTimeSeconds();
		NextDodgeTime = Now + Rng.FRandRange(0.2f, 0.8f);
		NextJetpackTime = Now + Rng.FRandRange(0.6f, 2.0f);
		NextFlankTime = Now + Rng.FRandRange(0.4f, 1.2f);
		NextPatrolTime = Now + Rng.FRandRange(0.5f, 2.0f);

		const float Interval = FMath::Max(0.05f, BrainEvaluateInterval * Rng.FRandRange(0.85f, 1.2f));
		const float FirstDelay = Rng.FRandRange(0.02f, Interval);
		World->GetTimerManager().SetTimer(
			BrainEvaluateTimer,
			FTimerDelegate::CreateWeakLambda(this, [this]() { EvaluateTactics(); }),
			Interval,
			true,
			FirstDelay);
	}

	EvaluateTactics();
}

void UNGSkirmisherEnemyBehavior::OnGraphStopped()
{
	SetSprintingDesired(false);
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
	MemoryUpdatedHandle.Reset();
	HealthChangedHandle.Reset();
	ShieldChangedHandle.Reset();
	ObservedMemory.Reset();
	ObservedASC.Reset();
	LastDiagnostic.Reset();
}

FString UNGSkirmisherEnemyBehavior::GetGraphDebugSummary() const
{
	FString Base = Super::GetGraphDebugSummary();
	if (!LastDiagnostic.IsEmpty())
	{
		Base += TEXT(" | ") + LastDiagnostic;
	}
	return Base;
}

void UNGSkirmisherEnemyBehavior::SetSprintingDesired(bool bSprint) const
{
	const ANGAIController* Controller = GetController();
	auto* ALSCharacter = Controller ? Cast<AALSBaseCharacter>(Controller->GetPawn()) : nullptr;
	if (!ALSCharacter) return;
	const EALSGait TargetGait = bSprint ? EALSGait::Sprinting : EALSGait::Running;
	if (ALSCharacter->GetDesiredGait() != TargetGait)
	{
		ALSCharacter->SetDesiredGait(TargetGait);
	}
}

void UNGSkirmisherEnemyBehavior::OnVitalChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue < Data.OldValue && GetWorld())
	{
		LastDamageTime = GetWorld()->GetTimeSeconds();
		EvaluateTactics();
	}
}

bool UNGSkirmisherEnemyBehavior::ProjectNavPoint(const APawn& Pawn, const FVector& Candidate, FVector& OutProjected) const
{
	const UWorld* World = GetWorld();
	if (!World || Candidate.ContainsNaN()) return false;

	if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
	{
		if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(Pawn.GetActorLocation()))
		{
			FVector Normal;
			return PlanetNav->ProjectPoint(Candidate, OutProjected, Normal, 4);
		}
	}

	if (auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		if (const auto* NavData = Navigation->GetNavDataForProps(Pawn.GetNavAgentPropertiesRef(), Pawn.GetActorLocation()))
		{
			FNavLocation NavLoc;
			if (Navigation->ProjectPointToNavigation(Candidate, NavLoc, FVector(220.f, 220.f, 500.f), NavData))
			{
				OutProjected = NavLoc.Location;
				return true;
			}
		}
	}
	return false;
}

bool UNGSkirmisherEnemyBehavior::IsPointClearOfAllies(const APawn& Pawn, const FVector& Point, float MinSeparation) const
{
	const UWorld* World = GetWorld();
	if (!World) return true;
	const UNGTeamComponent* MyTeam = UNGTeamComponent::Find(&Pawn);
	const double MinSepSq = FMath::Square(static_cast<double>(MinSeparation));
	for (TActorIterator<ANGBotCharacter> It(World); It; ++It)
	{
		const ANGBotCharacter* Other = *It;
		if (!IsValid(Other) || Other == &Pawn) continue;
		if (MyTeam && MyTeam->GetAttitudeTowards(Other) != ETeamAttitude::Friendly) continue;
		if (FVector::DistSquared(Other->GetActorLocation(), Point) < MinSepSq) return false;
	}
	return true;
}

bool UNGSkirmisherEnemyBehavior::ComputeCurvedFlankPoint(const APawn& Pawn, const FVector& TargetLoc, float StepDist, FVector& OutPoint)
{
	const FVector MyLoc = Pawn.GetActorLocation();
	FVector Up = FVector::UpVector;
	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(MyLoc))
			{
				Up = (MyLoc - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			}
		}
	}

	const FVector ToTarget = FVector::VectorPlaneProject(TargetLoc - MyLoc, Up).GetSafeNormal();
	if (ToTarget.IsNearlyZero()) return false;
	const FVector Right = FVector::CrossProduct(Up, ToTarget).GetSafeNormal();

	const float CandidateAngles[] = {
		FlankSideSign * Rng.FRandRange(45.f, 70.f),
		-FlankSideSign * Rng.FRandRange(45.f, 70.f),
		FlankSideSign * 85.f,
		-FlankSideSign * 85.f
	};
	for (float Deg : CandidateAngles)
	{
		const float Rad = FMath::DegreesToRadians(Deg);
		const FVector Dir = (ToTarget * FMath::Cos(Rad) + Right * FMath::Sin(Rad)).GetSafeNormal();
		FVector Projected;
		if (ProjectNavPoint(Pawn, MyLoc + Dir * StepDist, Projected) && IsPointClearOfAllies(Pawn, Projected, 240.f))
		{
			if (Rng.FRand() < 0.45f) FlankSideSign = -FlankSideSign;
			OutPoint = Projected;
			return true;
		}
	}
	return false;
}

bool UNGSkirmisherEnemyBehavior::ComputeJetpackDestination(const APawn& Pawn, const FVector& TargetLoc, bool bEvade, FVector& OutLanding)
{
	const FVector MyLoc = Pawn.GetActorLocation();
	FVector Up = FVector::UpVector;
	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(MyLoc))
			{
				Up = (MyLoc - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			}
		}
	}

	const FVector ToTarget = FVector::VectorPlaneProject(TargetLoc - MyLoc, Up);
	const double Dist = ToTarget.Size();
	if (Dist < 100.0) return false;
	const FVector Forward = ToTarget / Dist;
	const FVector Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();

	// UNGAIJetpackMoveState requires landing distance in [1000..6000] cm.
	const float JumpDist = bEvade
		? Rng.FRandRange(1150.f, 1850.f)
		: static_cast<float>(FMath::Clamp(Dist * 0.72, 1150.0, 2600.0));
	const float Angles[] = {
		bEvade ? (FlankSideSign * 105.f) : (FlankSideSign * 42.f),
		bEvade ? (-FlankSideSign * 105.f) : (-FlankSideSign * 42.f),
		FlankSideSign * 75.f,
		-FlankSideSign * 75.f
	};
	for (float Deg : Angles)
	{
		const float Rad = FMath::DegreesToRadians(Deg);
		const FVector Dir = (Forward * FMath::Cos(Rad) + Right * FMath::Sin(Rad)).GetSafeNormal();
		FVector Projected;
		if (ProjectNavPoint(Pawn, MyLoc + Dir * JumpDist, Projected)
			&& FVector::Dist(MyLoc, Projected) >= 1050.f
			&& IsPointClearOfAllies(Pawn, Projected, 260.f))
		{
			FlankSideSign = -FlankSideSign;
			OutLanding = Projected;
			return true;
		}
	}
	return false;
}

bool UNGSkirmisherEnemyBehavior::ComputePatrolDestination(const APawn& Pawn, FVector& OutPoint)
{
	const auto* Bot = Cast<ANGBotCharacter>(&Pawn);
	const float Radius = (Bot && Bot->GetPatrolRadius() > 150.f) ? Bot->GetPatrolRadius() : 700.f;
	const FVector Anchor = Bot ? Bot->GetPatrolAnchor() : Pawn.GetActorLocation();
	const FVector MyLoc = Pawn.GetActorLocation();

	FVector Up = FVector::UpVector;
	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(Anchor))
			{
				Up = (Anchor - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			}
		}
	}

	const FVector TangentA = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	const FVector TangentB = FVector::CrossProduct(Up, TangentA).GetSafeNormal();
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float Rad = Rng.FRandRange(-PI, PI);
		const float Dist = Rng.FRandRange(220.f, Radius);
		const FVector Candidate = Anchor + (TangentA * FMath::Cos(Rad) + TangentB * FMath::Sin(Rad)) * Dist;
		FVector Projected;
		if (ProjectNavPoint(Pawn, Candidate, Projected) && FVector::Dist(MyLoc, Projected) >= 200.f)
		{
			OutPoint = Projected;
			return true;
		}
	}
	return false;
}

void UNGSkirmisherEnemyBehavior::ApplyLateralDodgeInput(const APawn& Pawn, const FVector& ThreatLoc)
{
	APawn* MutablePawn = const_cast<APawn*>(&Pawn);
	const FVector MyLoc = Pawn.GetActorLocation();
	FVector Up = FVector::UpVector;
	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(MyLoc))
			{
				Up = (MyLoc - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			}
		}
	}

	const FVector ToThreat = FVector::VectorPlaneProject(ThreatLoc - MyLoc, Up).GetSafeNormal();
	const FVector Right = !ToThreat.IsNearlyZero()
		? FVector::CrossProduct(Up, ToThreat).GetSafeNormal()
		: Pawn.GetActorRightVector();
	const FVector DodgeDir = (Right * FlankSideSign - ToThreat * 0.2f).GetSafeNormal();
	FlankSideSign = -FlankSideSign;
	if (!DodgeDir.IsNearlyZero())
	{
		MutablePawn->AddMovementInput(DodgeDir, 1.f);
	}
}

TSubclassOf<UNGInventoryItemDefinition> UNGSkirmisherEnemyBehavior::ResolveWeaponItemClass(const ANGAIController& Controller) const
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
		if (ItemDef && UNGCombatComponent::GetWeaponDefinition(ItemDef) != nullptr)
		{
			return ItemDefClass;
		}
	}
	return nullptr;
}

TSubclassOf<UNGInventoryItemDefinition> UNGSkirmisherEnemyBehavior::ResolveJetpackItemClass(const ANGAIController& Controller) const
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
		if (ItemDef && Cast<UNGJetpackDefinition>(ItemDef->GetEquipmentDefinition()) != nullptr)
		{
			return ItemDefClass;
		}
	}
	return nullptr;
}

void UNGSkirmisherEnemyBehavior::EvaluateTactics()
{
	ANGAIController* Controller = GetController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Controller || !Pawn || !IsGraphRunning()) return;

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	const FVector MyLoc = Pawn->GetActorLocation();
	const UNGAIMemoryComponent* Memory = Controller->GetMemory();
	const FNGTargetMemory* Target = Memory ? Memory->GetTarget() : nullptr;
	const AActor* TargetActor = Target ? Target->Actor.Get() : nullptr;

	const UNGCombatComponent* Combat = Pawn->FindComponentByClass<UNGCombatComponent>();
	const UNGEquipmentComponent* Equipment = Pawn->FindComponentByClass<UNGEquipmentComponent>();
	const UNGEquipmentInstance* Weapon = Combat ? Combat->GetWeaponInstance() : nullptr;
	const ANGWeaponActor* WeaponActor = Combat ? Combat->GetWeaponActor() : nullptr;
	const UNGWeaponDefinition* WeaponDef = WeaponActor ? WeaponActor->GetDefinition() : nullptr;
	const bool bHasEquippedWeapon = Weapon && Equipment && Equipment->IsCurrent(Weapon) && WeaponActor != nullptr;
	const int32 MagAmmo = WeaponActor ? WeaponActor->GetMagazineAmmo() : (Combat ? Combat->GetMagazineAmmo() : 0);
	const bool bHasReserveAmmo = WeaponDef
		? (Combat && Combat->HasAvailableReserveAmmo(*WeaponDef))
		: (Combat && Combat->GetReserveAmmo() > 0);

	// Track focus on hostile target.
	if (Target && TargetActor)
	{
		if (Target->bVisible)
		{
			Controller->SetFocus(const_cast<AActor*>(TargetActor), EAIFocusPriority::Gameplay);
		}
		else
		{
			Controller->SetFocalPoint(Target->GetKnownLocation(), EAIFocusPriority::Gameplay);
		}
		bOwnsCombatFocus = true;
	}
	else if (bOwnsCombatFocus)
	{
		Controller->ClearFocus(EAIFocusPriority::Gameplay);
		bOwnsCombatFocus = false;
	}

	const FName MoveState = GetActiveState(LaneLocomotion);
	const FName CombatState = GetActiveState(LaneCombat);

	// --- Combat Lane ---
	if (CombatState == StateCombatIdle)
	{
		if (!bHasEquippedWeapon)
		{
			if (ResolveWeaponItemClass(*Controller) != nullptr)
			{
				SetSprintingDesired(false);
				LastDiagnostic = TEXT("EquipWeapon");
				PostEvent(LaneCombat, EvNeedEquip);
			}
			else
			{
				LastDiagnostic = TEXT("NoWeapon");
			}
		}
		else if (MagAmmo <= 0 && bHasReserveAmmo)
		{
			LastDiagnostic = TEXT("Reloading");
			PostEvent(LaneCombat, EvNeedReload);
		}
		else if (Target && Target->bVisible && TargetActor && MagAmmo > 0
			&& MoveState != StateDodgeRoll && MoveState != StateJetpackAssault && MoveState != StateEquipJetpack)
		{
			const double TargetDist = FVector::Dist(MyLoc, Target->LastSeenLocation);
			const FVector ShotOrigin = WeaponActor ? WeaponActor->GetShotOrigin() : Pawn->GetPawnViewLocation();
			if (TargetDist <= EngageRange
				&& UNGAIFireBurstState::HasClearShot(*Pawn, *TargetActor, Target->LastSeenLocation, ShotOrigin))
			{
				LastDiagnostic = FString::Printf(TEXT("Fire(%s,ammo=%d)"), *TargetActor->GetName(), MagAmmo);
				PostEvent(LaneCombat, EvEngageTarget);
			}
		}
	}
	else if (CombatState == StateFireBurst && (!Target || !Target->bVisible || !TargetActor))
	{
		PostEvent(LaneCombat, EvTargetLost);
	}

	// --- Locomotion Lane ---
	const UNGAbilitySystemComponent* ASC = Controller->GetReadyAbilitySystem(Pawn);
	const auto* Character = Cast<ACharacter>(Pawn);
	const auto* CharMovement = Character ? Character->GetCharacterMovement() : nullptr;
	const bool bOnGround = CharMovement && CharMovement->IsMovingOnGround();
	const bool bJetpackActive = ASC && ASC->HasMatchingGameplayTag(TAG_NGJetpackActive);
	const bool bJetpackEquipped = ASC && ASC->HasMatchingGameplayTag(TAG_NGJetpackEquipped);
	const bool bCanUseJetpack = bOnGround && !bJetpackActive && Now >= NextJetpackTime
		&& (bJetpackEquipped || ResolveJetpackItemClass(*Controller) != nullptr);

	if (bJetpackActive || MoveState == StateJetpackAssault || MoveState == StateEquipJetpack || MoveState == StateDodgeRoll)
	{
		return;
	}

	// Out of combat: roam/patrol aggressively.
	if (!Target || !TargetActor)
	{
		if (MoveState == StateHuntTarget || MoveState == StateSprintFlank || MoveState == StateReposition)
		{
			PostEvent(LaneLocomotion, EvTargetLost);
		}
		else if (MoveState == StateStandby && Now >= NextPatrolTime)
		{
			NextPatrolTime = Now + Rng.FRandRange(2.5f, 5.5f);
			FVector PatrolPoint;
			if (ComputePatrolDestination(*Pawn, PatrolPoint))
			{
				PendingPatrolDestination = PatrolPoint;
				LastDiagnostic = TEXT("Patrol");
				PostEvent(LaneLocomotion, EvPatrol);
			}
		}
		return;
	}

	// Assess incoming fire, damage pressure, and target geometry.
	const FVector TargetLoc = Target->GetKnownLocation();
	const double TargetDist = FVector::Dist(MyLoc, TargetLoc);
	const APawn* TargetPawn = Cast<APawn>(TargetActor);
	const UAbilitySystemComponent* TargetASC = TargetPawn ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetPawn) : nullptr;
	const bool bTargetAimingAtMe = TargetPawn && Target->bVisible && TargetASC
		&& (TargetASC->HasMatchingGameplayTag(TAG_NGFireCooldown) || TargetASC->HasMatchingGameplayTag(TAG_NGWeaponAiming))
		&& FVector::DotProduct(TargetPawn->GetBaseAimRotation().Vector(),
			(Pawn->GetPawnViewLocation() - Target->LastSeenLocation).GetSafeNormal()) > 0.94;

	const double DamagePressure = (LastDamageTime >= 0.)
		? FMath::Clamp(1.0 - (Now - LastDamageTime) / 2.2, 0.0, 1.0) : 0.0;
	const float MaxHP = ASC ? ASC->GetNumericAttribute(UNGHealthSet::GetMaxHealthAttribute()) : 0.f;
	const double HealthFrac = MaxHP > 0.f
		? FMath::Clamp(ASC->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()) / MaxHP, 0.0, 1.0) : 1.0;
	const double Danger = FMath::Clamp(FMath::Max(DamagePressure, bTargetAimingAtMe ? 0.7 : 0.0) * (1.0 + 0.4 * (1.0 - HealthFrac)), 0.0, 1.0);
	const double Elevation = FMath::Clamp((TargetLoc.Z - Pawn->GetPawnViewLocation().Z - 150.0) / 450.0, 0.0, 1.0);
	const FVector ShotOrigin = WeaponActor ? WeaponActor->GetShotOrigin() : Pawn->GetPawnViewLocation();
	const bool bLineBlocked = Target->bVisible
		&& !UNGAIFireBurstState::HasClearShot(*Pawn, *TargetActor, Target->LastSeenLocation, ShotOrigin);

	// 1. Reactive Dodge Roll when taking fire/damage on the ground.
	if (bOnGround && Danger >= 0.55 && Now >= NextDodgeTime
		&& ASC && !ASC->HasMatchingGameplayTag(TAG_NGRollActive) && !ASC->HasMatchingGameplayTag(TAG_NGDashActive))
	{
		LastDodgeThreatLocation = TargetLoc;
		NextDodgeTime = Now + FMath::Max(1.0f, DodgeCooldown * Rng.FRandRange(0.8f, 1.3f));
		LastDiagnostic = TEXT("DodgeRoll");
		PostEvent(LaneLocomotion, EvDodgeRoll);
		return;
	}

	// 2. Forward Jetpack Assault / Evade leap.
	const double JetpackScore = (bCanUseJetpack ? 1.0 : 0.0) * (
		0.22
		+ 0.55 * Danger
		+ 0.55 * Elevation
		+ (bLineBlocked ? 0.25 : 0.0)
		+ (TargetDist > 1350.0 ? 0.42 : 0.0)
		+ (ConsecutiveBurstsAtSpot >= 2 ? 0.28 : 0.0));

	if (JetpackScore >= 0.68 && CombatState != StateFireBurst)
	{
		const bool bEvadeJump = Danger >= 0.65 && TargetDist < 900.0;
		FVector Landing;
		if (ComputeJetpackDestination(*Pawn, TargetLoc, bEvadeJump, Landing))
		{
			PendingJetpackDestination = Landing;
			NextJetpackTime = Now + FMath::Max(1.5f, JetpackCooldown * Rng.FRandRange(0.8f, 1.3f));
			LastDiagnostic = bEvadeJump ? TEXT("Jetpack:Evade") : TEXT("Jetpack:Assault");
			PostEvent(LaneLocomotion, bJetpackEquipped ? EvJetpackLeap : EvJetpackEquip);
			return;
		}
	}

	// 3. High-speed Sprint Curved Flank (non-linear rush / strafe around player).
	if ((MoveState == StateStandby || MoveState == StatePatrol || MoveState == StateHuntTarget)
		&& (bLineBlocked || TargetDist < PreferredMinRange || Now >= NextFlankTime || ConsecutiveBurstsAtSpot >= 1)
		&& (bLineBlocked || CombatState != StateFireBurst))
	{
		const float StepDist = Rng.FRandRange(520.f, 920.f);
		FVector FlankPoint;
		if (ComputeCurvedFlankPoint(*Pawn, TargetLoc, StepDist, FlankPoint))
		{
			PendingFlankDestination = FlankPoint;
			NextFlankTime = Now + FMath::Max(1.0f, FlankCooldown * Rng.FRandRange(0.75f, 1.3f));
			LastDiagnostic = TEXT("SprintFlank");
			PostEvent(LaneLocomotion, EvSprintFlank);
			return;
		}
		if (MoveState == StateStandby)
		{
			NextFlankTime = Now + FlankCooldown;
			LastDiagnostic = TEXT("Reposition");
			PostEvent(LaneLocomotion, EvReposition);
			return;
		}
	}

	// 4. Hunt target when out of sight or out of preferred range.
	if ((MoveState == StateStandby || MoveState == StatePatrol)
		&& (!Target->bVisible || TargetDist > PreferredMaxRange))
	{
		LastDiagnostic = TEXT("HuntTarget");
		PostEvent(LaneLocomotion, EvHuntTarget);
	}
}
