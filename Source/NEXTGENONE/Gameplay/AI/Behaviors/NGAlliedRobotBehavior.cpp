#include "Gameplay/AI/Behaviors/NGAlliedRobotBehavior.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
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

using namespace NGAlliedRobotGraph;

void UNGAlliedRobotBehavior::BuildGraph()
{
	// Lane 1: Locomotion (Escort leader + leash return + tactical advance + flank/reposition)
	AddLane(LaneLocomotion)
		.SetInitialState(StateStandby)
		.AddState(StateStandby)
		.AddActionState<UNGAIMoveState>(StateEscortLeader, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			Move.DestinationType = ENGAIMoveDestination::FollowLeader;
			Move.AcceptanceRadius = FMath::Max(60.f, EscortHoldTolerance * 0.5f);
			Move.ActionTimeout = 12.f;
		})
		.AddActionState<UNGAIMoveState>(StateAdvanceToTarget, [](UNGAIMoveState& Move, ANGAIController&)
		{
			Move.DestinationType = ENGAIMoveDestination::LastKnownTarget;
			Move.AcceptanceRadius = 150.f;
			Move.ActionTimeout = 6.f;
		})
		.AddActionState<UNGAIMoveState>(StateReposition, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			float MinDist = 600.f, MaxDist = 1400.f;
			GetRoleRangeBand(MinDist, MaxDist);
			Move.DestinationType = ENGAIMoveDestination::Reposition;
			Move.MinTargetDistance = MinDist;
			Move.MaxTargetDistance = MaxDist;
			Move.MinMoveDistance = ActiveRole == ENGAlliedRobotRole::Flanker ? 320.f : 220.f;
			Move.AcceptanceRadius = 85.f;
			Move.ActionTimeout = 5.5f;
		})
		.AddActionState<UNGAIMoveState>(StateTacticalStep, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			Move.DestinationType = ENGAIMoveDestination::Point;
			Move.bRelativeToPawn = false;
			Move.Destination = PendingTacticalDestination;
			Move.AcceptanceRadius = 90.f;
			Move.ActionTimeout = 6.f;
		})
		.AddActionState<UNGAIEquipItemState>(StateEquipJetpack, [this](UNGAIEquipItemState& Equip, ANGAIController& Controller)
		{
			Equip.ItemClass = ResolveJetpackItemClass(Controller);
			Equip.ActionTimeout = 4.f;
		})
		.AddActionState<UNGAIJetpackMoveState>(StateJetpackLeap, [this](UNGAIJetpackMoveState& Flight, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			Flight.Destination = PendingJetpackDestination;
			Flight.ThrustDuration = Rng.FRandRange(0.55f, 0.80f);
			Flight.ThrustScale = Rng.FRandRange(0.58f, 0.72f);
			Flight.AcceptanceRadius = 150.f;
			Flight.SteeringAirControl = 0.95f;
			Flight.ActionTimeout = 7.5f;
		})
		.AddActionState<UNGAIMoveState>(StateMoveToOrder, [this](UNGAIMoveState& Move, ANGAIController&)
		{
			ConsecutiveBurstsAtSpot = 0;
			Move.DestinationType = ENGAIMoveDestination::Point;
			Move.bRelativeToPawn = false;
			Move.Destination = ResolveOrderSlotLocation();
			Move.AcceptanceRadius = 110.f;
			Move.ActionTimeout = 14.f;
		})
		.AddState(StateHoldOrder)
		.AddWaitState(StateMoveCooldown, MoveRetryCooldown, NGAIEvents::Succeeded)

		.AddAnyTransition(EvOrderMove, StateMoveToOrder, nullptr, true)
		.AddAnyTransition(EvOrderRecall, StateEscortLeader)
		.AddAnyTransition(EvOrderAttack, StateAdvanceToTarget, nullptr, true)

		.AddTransition(StateStandby, EvLeaderMoved, StateEscortLeader)
		.AddTransition(StateStandby, EvLeashExceeded, StateEscortLeader)
		.AddTransition(StateStandby, EvNeedAdvance, StateAdvanceToTarget)
		.AddTransition(StateStandby, EvReposition, StateReposition)
		.AddTransition(StateStandby, EvTacticalStep, StateTacticalStep)
		.AddTransition(StateStandby, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateStandby, EvJetpackLeap, StateJetpackLeap)

		.AddTransition(StateEscortLeader, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateEscortLeader, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateEscortLeader, EvNeedAdvance, StateAdvanceToTarget)
		.AddTransition(StateEscortLeader, EvReposition, StateReposition)
		.AddTransition(StateEscortLeader, EvTacticalStep, StateTacticalStep)
		.AddTransition(StateEscortLeader, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateEscortLeader, EvJetpackLeap, StateJetpackLeap)

		.AddTransition(StateAdvanceToTarget, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateAdvanceToTarget, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateAdvanceToTarget, EvLeashExceeded, StateEscortLeader)
		.AddTransition(StateAdvanceToTarget, EvTargetLost, StateEscortLeader)
		.AddTransition(StateAdvanceToTarget, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateAdvanceToTarget, EvJetpackLeap, StateJetpackLeap)

		.AddTransition(StateReposition, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateReposition, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateReposition, EvLeashExceeded, StateEscortLeader)
		.AddTransition(StateReposition, EvTargetLost, StateEscortLeader)

		.AddTransition(StateTacticalStep, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateTacticalStep, NGAIEvents::Failed, StateMoveCooldown)
		.AddTransition(StateTacticalStep, EvLeashExceeded, StateEscortLeader)
		.AddTransition(StateTacticalStep, EvTargetLost, StateEscortLeader)

		.AddTransition(StateEquipJetpack, NGAIEvents::Succeeded, StateJetpackLeap)
		.AddTransition(StateEquipJetpack, NGAIEvents::Failed, StateMoveCooldown)

		.AddTransition(StateJetpackLeap, NGAIEvents::Succeeded, StateStandby)
		.AddTransition(StateJetpackLeap, NGAIEvents::Failed, StateMoveCooldown)

		.AddTransition(StateMoveToOrder, NGAIEvents::Succeeded, StateHoldOrder)
		.AddTransition(StateMoveToOrder, NGAIEvents::Failed, StateHoldOrder)
		.AddTransition(StateMoveToOrder, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateMoveToOrder, EvJetpackLeap, StateJetpackLeap)

		.AddTransition(StateHoldOrder, EvReposition, StateReposition)
		.AddTransition(StateHoldOrder, EvTacticalStep, StateTacticalStep)
		.AddTransition(StateHoldOrder, EvJetpackEquip, StateEquipJetpack)
		.AddTransition(StateHoldOrder, EvJetpackLeap, StateJetpackLeap)

		.AddTransition(StateMoveCooldown, NGAIEvents::Succeeded, StateStandby);

	// Lane 2: Combat Support (Auto-equip weapon + fire bursts with per-role/random variance + reload)
	AddLane(LaneCombat)
		.SetInitialState(StateCombatIdle)
		.AddState(StateCombatIdle)
		.AddActionState<UNGAIEquipItemState>(StateEquipWeapon, [this](UNGAIEquipItemState& Equip, ANGAIController& Controller)
		{
			Equip.ItemClass = ResolveWeaponItemClass(Controller);
			Equip.ActionTimeout = 4.f;
		})
		.AddActionState<UNGAIFireBurstState>(StateFireBurst, [this](UNGAIFireBurstState& Fire, ANGAIController&)
		{
			++ConsecutiveBurstsAtSpot;
			const float RoleBurstMult = ActiveRole == ENGAlliedRobotRole::Overwatch ? 1.3f
				: (ActiveRole == ENGAlliedRobotRole::Flanker ? 0.8f : 1.0f);
			const float Jitter = Rng.FRandRange(0.75f, 1.25f);
			Fire.BurstDuration = FMath::Max(0.25f, BurstDuration * RoleBurstMult * Jitter);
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
				const float RoleCooldownMult = ActiveRole == ENGAlliedRobotRole::Vanguard ? 0.85f
					: (ActiveRole == ENGAlliedRobotRole::Overwatch ? 1.2f : 1.0f);
				const float Delay = FMath::Max(0.08f, BurstCooldown * RoleCooldownMult * Rng.FRandRange(0.7f, 1.4f));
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

void UNGAlliedRobotBehavior::AssignSquadRoleAndFormation()
{
	ANGAIController* Controller = GetController();
	ANGBotCharacter* Bot = Controller ? Cast<ANGBotCharacter>(Controller->GetPawn()) : nullptr;
	UWorld* World = GetWorld();

	const uint32 Seed = GetUniqueID() ^ (Bot ? Bot->GetUniqueID() * 2654435761u : 1337u);
	Rng.Initialize(static_cast<int32>(Seed));

	SquadSlotIndex = 0;
	if (Bot && World)
	{
		const UNGTeamComponent* MyTeam = UNGTeamComponent::Find(Bot);
		TArray<ANGBotCharacter*> SquadMates;
		for (TActorIterator<ANGBotCharacter> It(World); It; ++It)
		{
			ANGBotCharacter* Other = *It;
			if (!IsValid(Other) || !Other->ShouldEscortLeader()) continue;
			if (MyTeam && MyTeam->GetAttitudeTowards(Other) != ETeamAttitude::Friendly) continue;
			SquadMates.Add(Other);
		}
		SquadMates.Sort([](const ANGBotCharacter& A, const ANGBotCharacter& B)
		{
			return A.GetUniqueID() < B.GetUniqueID();
		});
		const int32 FoundIdx = SquadMates.IndexOfByKey(Bot);
		if (FoundIdx != INDEX_NONE)
		{
			SquadSlotIndex = FoundIdx;
		}
	}

	if (TacticalRole != ENGAlliedRobotRole::Auto)
	{
		ActiveRole = TacticalRole;
	}
	else
	{
		static constexpr ENGAlliedRobotRole RoleCycle[] = {
			ENGAlliedRobotRole::Vanguard,
			ENGAlliedRobotRole::Flanker,
			ENGAlliedRobotRole::Overwatch
		};
		ActiveRole = RoleCycle[SquadSlotIndex % UE_ARRAY_COUNT(RoleCycle)];
	}

	if (bAutoSpreadFormation && Bot && Bot->ShouldEscortLeader())
	{
		// Fan friendly bots around the leader so they don't stack on one escort slot.
		static constexpr float SlotAngles[] = { -125.f, 125.f, 180.f, -65.f, 65.f, -155.f, 155.f };
		static constexpr float SlotDistances[] = { 340.f, 410.f, 500.f, 380.f, 450.f, 560.f, 560.f };
		const int32 Ring = SquadSlotIndex / UE_ARRAY_COUNT(SlotAngles);
		const int32 Idx = SquadSlotIndex % UE_ARRAY_COUNT(SlotAngles);
		Bot->EscortAngleDegrees = SlotAngles[Idx] + Rng.FRandRange(-10.f, 10.f);
		Bot->EscortDistance = SlotDistances[Idx] + Ring * 160.f + Rng.FRandRange(-25.f, 25.f);
	}
}

void UNGAlliedRobotBehavior::ScheduleNextReposition(double Now, float Multiplier)
{
	const float RoleMult = ActiveRole == ENGAlliedRobotRole::Flanker ? 0.65f
		: (ActiveRole == ENGAlliedRobotRole::Overwatch ? 1.55f : 1.0f);
	const float Interval = FMath::Max(1.0f, RepositionCooldown * RoleMult * Multiplier * Rng.FRandRange(0.75f, 1.35f));
	NextRepositionTime = Now + Interval;
}

void UNGAlliedRobotBehavior::ScheduleNextPerimeterShift(double Now)
{
	NextPerimeterShiftTime = Now + Rng.FRandRange(4.0f, 8.5f);
}

void UNGAlliedRobotBehavior::OnVitalChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue < Data.OldValue && GetWorld())
	{
		LastDamageTime = GetWorld()->GetTimeSeconds();
		EvaluateTactics();
	}
}

bool UNGAlliedRobotBehavior::ProjectNavPoint(const APawn& Pawn, const FVector& Candidate, FVector& OutProjected) const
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

bool UNGAlliedRobotBehavior::IsPointClearOfAllies(const APawn& Pawn, const FVector& Point, float MinSeparation) const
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

bool UNGAlliedRobotBehavior::ComputeCurvedFlankPoint(const APawn& Pawn, const FVector& TargetLoc, float StepDist, FVector& OutPoint)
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

	// Try preferred flank arc first, then alternate side, then wider/tighter angles.
	const float BaseAngleDeg = ActiveRole == ENGAlliedRobotRole::Flanker ? 58.f
		: (ActiveRole == ENGAlliedRobotRole::Overwatch ? 72.f : 42.f);
	const float CandidateAngles[] = {
		FlankSideSign * (BaseAngleDeg + Rng.FRandRange(-10.f, 12.f)),
		-FlankSideSign * (BaseAngleDeg + Rng.FRandRange(-10.f, 12.f)),
		FlankSideSign * 85.f,
		-FlankSideSign * 85.f
	};

	for (float Deg : CandidateAngles)
	{
		const float Rad = FMath::DegreesToRadians(Deg);
		const FVector Dir = (ToTarget * FMath::Cos(Rad) + Right * FMath::Sin(Rad)).GetSafeNormal();
		const FVector Candidate = MyLoc + Dir * StepDist;
		FVector Projected;
		if (ProjectNavPoint(Pawn, Candidate, Projected) && IsPointClearOfAllies(Pawn, Projected, 240.f))
		{
			if (Rng.FRand() < 0.35f) FlankSideSign = -FlankSideSign;
			OutPoint = Projected;
			return true;
		}
	}
	return false;
}

bool UNGAlliedRobotBehavior::ComputeJetpackDestination(const APawn& Pawn, const FVector& DesiredAnchor, bool bCombatFlank, FVector& OutLanding)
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

	const FVector ToAnchor = FVector::VectorPlaneProject(DesiredAnchor - MyLoc, Up);
	const double Dist = ToAnchor.Size();
	if (Dist < 100.0) return false;
	const FVector Forward = ToAnchor / Dist;
	const FVector Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();

	// UNGAIJetpackMoveState requires landing distance in [1000..6000] cm.
	if (!bCombatFlank)
	{
		if (Dist < 1080.0) return false;
		const double JumpDist = FMath::Clamp(Dist - 180.0, 1080.0, 4200.0);
		const float SideOffset = FlankSideSign * Rng.FRandRange(120.f, 280.f);
		FVector Projected;
		if (ProjectNavPoint(Pawn, MyLoc + Forward * JumpDist + Right * SideOffset, Projected)
			&& FVector::Dist(MyLoc, Projected) >= 1050.f)
		{
			OutLanding = Projected;
			return true;
		}
		if (ProjectNavPoint(Pawn, DesiredAnchor, Projected) && FVector::Dist(MyLoc, Projected) >= 1050.f)
		{
			OutLanding = Projected;
			return true;
		}
		return false;
	}

	// Combat jetpack leap: wide lateral flank/high-ground hop around the enemy.
	const float JumpDist = Rng.FRandRange(1150.f, 1950.f);
	const float Angles[] = { FlankSideSign * 55.f, -FlankSideSign * 55.f, FlankSideSign * 90.f, -FlankSideSign * 90.f };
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

bool UNGAlliedRobotBehavior::ComputePerimeterWatchPoint(const APawn& Pawn, const FVector& Anchor, FVector& OutPoint)
{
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
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const float Rad = Rng.FRandRange(-PI, PI);
		const float Radius = Rng.FRandRange(240.f, 460.f);
		const FVector Candidate = Anchor + (TangentA * FMath::Cos(Rad) + TangentB * FMath::Sin(Rad)) * Radius;
		FVector Projected;
		if (ProjectNavPoint(Pawn, Candidate, Projected)
			&& FVector::Dist(MyLoc, Projected) >= 160.f
			&& IsPointClearOfAllies(Pawn, Projected, 230.f))
		{
			OutPoint = Projected;
			return true;
		}
	}
	return false;
}

void UNGAlliedRobotBehavior::GetRoleRangeBand(float& OutMinDist, float& OutMaxDist) const
{
	switch (ActiveRole)
	{
	case ENGAlliedRobotRole::Vanguard:
		OutMinDist = 420.f;
		OutMaxDist = FMath::Min(EngageRange * 0.6f, 1100.f);
		break;
	case ENGAlliedRobotRole::Flanker:
		OutMinDist = 620.f;
		OutMaxDist = FMath::Min(EngageRange * 0.78f, 1500.f);
		break;
	case ENGAlliedRobotRole::Overwatch:
	default:
		OutMinDist = 900.f;
		OutMaxDist = FMath::Min(EngageRange * 0.92f, 2000.f);
		break;
	}
	OutMaxDist = FMath::Max(OutMinDist + 200.f, OutMaxDist);
}

const TCHAR* UNGAlliedRobotBehavior::GetActiveRoleName() const
{
	switch (ActiveRole)
	{
	case ENGAlliedRobotRole::Vanguard: return TEXT("Vanguard");
	case ENGAlliedRobotRole::Flanker: return TEXT("Flanker");
	case ENGAlliedRobotRole::Overwatch: return TEXT("Overwatch");
	default: return TEXT("Auto");
	}
}

const TCHAR* UNGAlliedRobotBehavior::GetActiveOrderName() const
{
	switch (ActiveOrder)
	{
	case ENGAlliedRobotOrder::GuardLocation: return TEXT("Guard");
	case ENGAlliedRobotOrder::AttackTarget: return TEXT("Attack");
	case ENGAlliedRobotOrder::FollowLeader:
	default: return TEXT("Escort");
	}
}

FVector UNGAlliedRobotBehavior::ResolveOrderSlotLocation() const
{
	if (OrderLocation.ContainsNaN()) return FVector::ZeroVector;
	if (SquadSlotIndex == 0) return OrderLocation;

	const float AngleRad = FMath::DegreesToRadians(static_cast<float>((SquadSlotIndex * 115) % 360));
	const float Radius = 180.f + (SquadSlotIndex / 3) * 140.f;

	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(OrderLocation))
			{
				const FVector Up = (OrderLocation - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				const FVector TangentA = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
				const FVector TangentB = FVector::CrossProduct(Up, TangentA).GetSafeNormal();
				const FVector Candidate = OrderLocation + (TangentA * FMath::Cos(AngleRad) + TangentB * FMath::Sin(AngleRad)) * Radius;
				FVector Projected, Normal;
				if (PlanetNav->ProjectPoint(Candidate, Projected, Normal, 4))
				{
					return Projected;
				}
			}
		}
	}

	return OrderLocation + FVector(FMath::Cos(AngleRad), FMath::Sin(AngleRad), 0.f) * Radius;
}

int32 UNGAlliedRobotBehavior::DispatchPingOrder(const APawn& Commander, const FVector& WorldLocation, AActor* HitActor)
{
	UWorld* World = Commander.GetWorld();
	if (!World || !Commander.HasAuthority() || WorldLocation.ContainsNaN()) return 0;

	const UNGTeamComponent* CommanderTeam = UNGTeamComponent::Find(&Commander);
	if (!CommanderTeam || CommanderTeam->GetTeamName().IsNone()) return 0;

	ENGAlliedRobotOrder Order = ENGAlliedRobotOrder::GuardLocation;
	AActor* TargetActor = nullptr;

	if (const APawn* HitPawn = Cast<APawn>(HitActor))
	{
		const ETeamAttitude::Type Attitude = CommanderTeam->GetAttitudeTowards(HitPawn);
		if (Attitude == ETeamAttitude::Hostile)
		{
			const auto* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(HitPawn);
			if (!TargetASC || !TargetASC->HasMatchingGameplayTag(TAG_NGDead))
			{
				Order = ENGAlliedRobotOrder::AttackTarget;
				TargetActor = HitActor;
			}
		}
		else if (Attitude == ETeamAttitude::Friendly && HitPawn->IsA<ANGBotCharacter>())
		{
			Order = ENGAlliedRobotOrder::FollowLeader;
		}
	}

	if (Order == ENGAlliedRobotOrder::GuardLocation
		&& FVector::DistSquared(Commander.GetActorLocation(), WorldLocation) <= FMath::Square(260.f))
	{
		Order = ENGAlliedRobotOrder::FollowLeader;
	}

	int32 DispatchedCount = 0;
	for (TActorIterator<ANGAIController> It(World); It; ++It)
	{
		ANGAIController* AI = *It;
		APawn* BotPawn = AI ? AI->GetPawn() : nullptr;
		if (!AI || !AI->HasAuthority() || !IsValid(BotPawn) || BotPawn == &Commander) continue;
		if (CommanderTeam->GetAttitudeTowards(BotPawn) != ETeamAttitude::Friendly) continue;

		if (auto* RobotBehavior = Cast<UNGAlliedRobotBehavior>(AI->GetActiveNativeBehavior()))
		{
			if (RobotBehavior->IsGraphRunning())
			{
				RobotBehavior->ReceivePingOrder(Order, &Commander, WorldLocation, TargetActor);
				++DispatchedCount;
			}
		}
	}
	return DispatchedCount;
}

void UNGAlliedRobotBehavior::ReceivePingOrder(
	ENGAlliedRobotOrder NewOrder,
	const APawn* Commander,
	const FVector& WorldLocation,
	AActor* TargetActor)
{
	if (!IsGraphRunning()) return;
	ANGAIController* Controller = GetController();
	if (!Controller) return;

	if (auto* Bot = Cast<ANGBotCharacter>(Controller->GetPawn()); Bot && Commander)
	{
		Bot->SetEscortLeader(const_cast<APawn*>(Commander));
	}

	ActiveOrder = NewOrder;
	OrderLocation = WorldLocation;
	OrderTarget = TargetActor;

	switch (NewOrder)
	{
	case ENGAlliedRobotOrder::GuardLocation:
		LastDiagnostic = TEXT("PingOrder:Guard");
		PostEvent(LaneLocomotion, EvOrderMove);
		break;

	case ENGAlliedRobotOrder::AttackTarget:
		LastDiagnostic = TargetActor
			? FString::Printf(TEXT("PingOrder:Attack(%s)"), *TargetActor->GetName())
			: TEXT("PingOrder:Attack");
		if (TargetActor && Controller->GetMemory())
		{
			Controller->GetMemory()->ReportSquadContact(TargetActor, WorldLocation);
		}
		PostEvent(LaneLocomotion, EvOrderAttack);
		break;

	case ENGAlliedRobotOrder::FollowLeader:
	default:
		OrderTarget.Reset();
		LastDiagnostic = TEXT("PingOrder:Recall");
		PostEvent(LaneLocomotion, EvOrderRecall);
		break;
	}
}

void UNGAlliedRobotBehavior::OnGraphStarted()
{
	ANGAIController* Controller = GetController();
	if (!Controller) return;

	AssignSquadRoleAndFormation();
	FlankSideSign = (SquadSlotIndex % 2 == 0) ? 1 : -1;
	ConsecutiveBurstsAtSpot = 0;
	LastDamageTime = -10.;

	if (UNGAIMemoryComponent* Memory = Controller->GetMemory())
	{
		ObservedMemory = Memory;
		MemoryUpdatedHandle = Memory->OnMemoryUpdated.AddUObject(this, &ThisClass::EvaluateTactics);
	}

	if (UNGAbilitySystemComponent* ASC = Controller->GetReadyAbilitySystem(Controller->GetPawn()))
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
		ScheduleNextReposition(Now, 0.6f);
		ScheduleNextPerimeterShift(Now);
		NextBlockedRepositionTime = Now;
		NextJetpackTime = Now + Rng.FRandRange(0.5f, 2.0f);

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

void UNGAlliedRobotBehavior::OnGraphStopped()
{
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
	ActiveOrder = ENGAlliedRobotOrder::FollowLeader;
	OrderTarget.Reset();
	MemoryUpdatedHandle.Reset();
	HealthChangedHandle.Reset();
	ShieldChangedHandle.Reset();
	ObservedMemory.Reset();
	ObservedASC.Reset();
	LastDiagnostic.Reset();
}

FString UNGAlliedRobotBehavior::GetGraphDebugSummary() const
{
	FString Base = FString::Printf(TEXT("%s [%s#%d|%s]"),
		*Super::GetGraphDebugSummary(), GetActiveRoleName(), SquadSlotIndex, GetActiveOrderName());
	if (!LastDiagnostic.IsEmpty())
	{
		Base += TEXT(" | ") + LastDiagnostic;
	}
	return Base;
}

TSubclassOf<UNGInventoryItemDefinition> UNGAlliedRobotBehavior::ResolveWeaponItemClass(const ANGAIController& Controller) const
{
	if (WeaponItemClass)
	{
		return WeaponItemClass;
	}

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

TSubclassOf<UNGInventoryItemDefinition> UNGAlliedRobotBehavior::ResolveJetpackItemClass(const ANGAIController& Controller) const
{
	if (JetpackItemClass)
	{
		return JetpackItemClass;
	}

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

void UNGAlliedRobotBehavior::EvaluateTactics()
{
	ANGAIController* Controller = GetController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Controller || !Pawn || !IsGraphRunning()) return;

	const auto* Bot = Cast<ANGBotCharacter>(Pawn);
	const APawn* Leader = Bot ? Bot->ResolveEscortLeader() : nullptr;
	const FVector MyLoc = Pawn->GetActorLocation();

	double LeaderDist = 0.;
	bool bLeashExceeded = false;
	bool bShouldFollowLeader = false;
	if (Bot && Leader)
	{
		LeaderDist = FVector::Dist(MyLoc, Leader->GetActorLocation());
		bLeashExceeded = LeaderDist > Bot->GetEscortLeashDistance();
		const float DesiredDistance = FMath::Max(150.f, Bot->GetEscortDistance());
		bShouldFollowLeader = LeaderDist > DesiredDistance + EscortHoldTolerance;
	}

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

	// Keep the robot oriented toward known hostiles so Sight perception doesn't drop while escorting.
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

	// --- Combat Lane Decisions ---
	const FName CombatState = GetActiveState(LaneCombat);
	if (CombatState == StateCombatIdle)
	{
		if (!bHasEquippedWeapon)
		{
			if (ResolveWeaponItemClass(*Controller) != nullptr)
			{
				LastDiagnostic = TEXT("EquippingWeapon");
				PostEvent(LaneCombat, EvNeedEquip);
			}
			else
			{
				LastDiagnostic = TEXT("NoWeaponInInventory");
			}
		}
		else if (MagAmmo <= 0 && bHasReserveAmmo)
		{
			LastDiagnostic = TEXT("Reloading");
			PostEvent(LaneCombat, EvNeedReload);
		}
		else if (Target && Target->bVisible && TargetActor && MagAmmo > 0)
		{
			const double TargetDist = FVector::Dist(MyLoc, Target->LastSeenLocation);
			const FVector ShotOrigin = WeaponActor ? WeaponActor->GetShotOrigin() : Pawn->GetPawnViewLocation();
			if (TargetDist > EngageRange)
			{
				LastDiagnostic = FString::Printf(TEXT("TgtOutOfRange(%.0f)"), TargetDist);
			}
			else if (!UNGAIFireBurstState::HasClearShot(*Pawn, *TargetActor, Target->LastSeenLocation, ShotOrigin))
			{
				LastDiagnostic = TEXT("NoClearShot");
			}
			else
			{
				LastDiagnostic = FString::Printf(TEXT("Engaging(%s,ammo=%d)"), *TargetActor->GetName(), MagAmmo);
				PostEvent(LaneCombat, EvEngageTarget);
			}
		}
		else if (!Target || !TargetActor)
		{
			LastDiagnostic = FString::Printf(TEXT("NoHostile(ammo=%d)"), MagAmmo);
		}
		else if (!Target->bVisible)
		{
			LastDiagnostic = FString::Printf(TEXT("TgtNotVisible(%s)"), *TargetActor->GetName());
		}
		else
		{
			LastDiagnostic = TEXT("OutOfAmmo");
		}
	}
	else if (CombatState == StateFireBurst && (!Target || !Target->bVisible || !TargetActor))
	{
		LastDiagnostic = TEXT("TargetLost");
		PostEvent(LaneCombat, EvTargetLost);
	}

	// --- Locomotion Lane: Utility-based Next-Step Planner (Jetpack + Curved Flanks + Perimeter Watch) ---
	const FName MoveState = GetActiveState(LaneLocomotion);
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	const UNGAbilitySystemComponent* ASC = Controller->GetReadyAbilitySystem(Pawn);
	const auto* Character = Cast<ACharacter>(Pawn);
	const auto* CharMovement = Character ? Character->GetCharacterMovement() : nullptr;
	const bool bOnGround = CharMovement && CharMovement->IsMovingOnGround();
	const bool bJetpackActive = ASC && ASC->HasMatchingGameplayTag(TAG_NGJetpackActive);
	const bool bJetpackEquipped = ASC && ASC->HasMatchingGameplayTag(TAG_NGJetpackEquipped);
	const bool bCanUseJetpack = bOnGround && !bJetpackActive && Now >= NextJetpackTime
		&& (bJetpackEquipped || ResolveJetpackItemClass(*Controller) != nullptr);

	auto TryTriggerJetpack = [&](const FVector& DesiredAnchor, bool bCombatFlank, const TCHAR* Reason) -> bool
	{
		if (!bCanUseJetpack) return false;
		FVector Landing;
		if (!ComputeJetpackDestination(*Pawn, DesiredAnchor, bCombatFlank, Landing)) return false;
		PendingJetpackDestination = Landing;
		NextJetpackTime = Now + FMath::Max(1.5f, JetpackCooldown * Rng.FRandRange(0.8f, 1.35f));
		LastDiagnostic = FString::Printf(TEXT("Jetpack:%s"), Reason);
		PostEvent(LaneLocomotion, bJetpackEquipped ? EvJetpackLeap : EvJetpackEquip);
		return true;
	};

	if (bJetpackActive || MoveState == StateJetpackLeap || MoveState == StateEquipJetpack)
	{
		return;
	}

	// Validate active AttackTarget order: revert to FollowLeader if pinged target died/vanished.
	if (ActiveOrder == ENGAlliedRobotOrder::AttackTarget)
	{
		AActor* OrderedEnemy = OrderTarget.Get();
		const auto* OrderedASC = OrderedEnemy ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OrderedEnemy) : nullptr;
		const bool bOrderAlive = IsValid(OrderedEnemy) && (!OrderedASC || !OrderedASC->HasMatchingGameplayTag(TAG_NGDead));
		if (!bOrderAlive)
		{
			ActiveOrder = ENGAlliedRobotOrder::FollowLeader;
			OrderTarget.Reset();
			PostEvent(LaneLocomotion, EvOrderRecall);
			return;
		}
	}

	// GuardLocation order holds the pinged perimeter (with jetpack leap for distant pings & live watch shifts).
	if (ActiveOrder == ENGAlliedRobotOrder::GuardLocation)
	{
		const FVector GuardSlot = ResolveOrderSlotLocation();
		const double GuardDist = FVector::Dist(MyLoc, GuardSlot);
		if (MoveState == StateMoveToOrder && GuardDist > 1200.0 && TryTriggerJetpack(GuardSlot, false, TEXT("GuardJump")))
		{
			return;
		}
		if (MoveState == StateStandby)
		{
			if (GuardDist > 260.0)
			{
				if (!TryTriggerJetpack(GuardSlot, false, TEXT("GuardJump")))
				{
					PostEvent(LaneLocomotion, EvOrderMove);
				}
			}
			else if (!Target && Now >= NextPerimeterShiftTime)
			{
				ScheduleNextPerimeterShift(Now);
				FVector WatchPoint;
				if (ComputePerimeterWatchPoint(*Pawn, OrderLocation, WatchPoint))
				{
					PendingTacticalDestination = WatchPoint;
					PostEvent(LaneLocomotion, EvTacticalStep);
				}
			}
			return;
		}
		if (MoveState == StateHoldOrder)
		{
			if (Target && TargetActor)
			{
				const FVector ShotOrigin = WeaponActor ? WeaponActor->GetShotOrigin() : Pawn->GetPawnViewLocation();
				const bool bLineBlocked = Target->bVisible
					&& !UNGAIFireBurstState::HasClearShot(*Pawn, *TargetActor, Target->LastSeenLocation, ShotOrigin);
				if (bLineBlocked && Now >= NextBlockedRepositionTime && GuardDist < 650.0)
				{
					NextBlockedRepositionTime = Now + 1.5;
					PostEvent(LaneLocomotion, EvReposition);
				}
			}
			else if (Now >= NextPerimeterShiftTime)
			{
				ScheduleNextPerimeterShift(Now);
				FVector WatchPoint;
				if (ComputePerimeterWatchPoint(*Pawn, OrderLocation, WatchPoint))
				{
					PendingTacticalDestination = WatchPoint;
					PostEvent(LaneLocomotion, EvTacticalStep);
				}
			}
		}
		return;
	}

	// Leash catch-up: jetpack boost if far behind leader, otherwise sprint/escort back.
	if (bLeashExceeded && ActiveOrder != ENGAlliedRobotOrder::AttackTarget)
	{
		if (Leader && LeaderDist > 1250.0 && TryTriggerJetpack(Leader->GetActorLocation(), false, TEXT("CatchUp")))
		{
			return;
		}
		if (MoveState != StateEscortLeader)
		{
			PostEvent(LaneLocomotion, EvLeashExceeded);
		}
		return;
	}

	// Out of combat: escort leader or perform subtle perimeter watch shifts instead of freezing.
	if (!Target || !TargetActor)
	{
		if (MoveState == StateAdvanceToTarget || MoveState == StateReposition)
		{
			PostEvent(LaneLocomotion, EvTargetLost);
		}
		else if (MoveState == StateStandby)
		{
			if (bShouldFollowLeader)
			{
				if (Leader && LeaderDist > 1350.0 && TryTriggerJetpack(Leader->GetActorLocation(), false, TEXT("EscortJump")))
				{
					return;
				}
				PostEvent(LaneLocomotion, EvLeaderMoved);
			}
			else if (Leader && Now >= NextPerimeterShiftTime)
			{
				ScheduleNextPerimeterShift(Now);
				FVector WatchPoint;
				if (ComputePerimeterWatchPoint(*Pawn, Leader->GetActorLocation(), WatchPoint))
				{
					PendingTacticalDestination = WatchPoint;
					PostEvent(LaneLocomotion, EvTacticalStep);
				}
			}
		}
		return;
	}

	// Combat Utility Scoring for the most logical next step:
	const FVector TargetLoc = Target->GetKnownLocation();
	const double TargetDist = FVector::Dist(MyLoc, TargetLoc);
	float MinRoleDist = 500.f, MaxRoleDist = EngageRange * 0.85f;
	GetRoleRangeBand(MinRoleDist, MaxRoleDist);
	const bool bOutOfEngageRange = !Target->bVisible || TargetDist > MaxRoleDist;
	const bool bTooCloseForRole = Target->bVisible && TargetDist < MinRoleDist * 0.85f;
	const bool bSafeToManeuver = ActiveOrder == ENGAlliedRobotOrder::AttackTarget
		|| !Bot || !Leader || LeaderDist < Bot->GetEscortLeashDistance() * 0.85;
	const FVector ShotOrigin = WeaponActor ? WeaponActor->GetShotOrigin() : Pawn->GetPawnViewLocation();
	const bool bLineBlocked = Target->bVisible
		&& !UNGAIFireBurstState::HasClearShot(*Pawn, *TargetActor, Target->LastSeenLocation, ShotOrigin);

	const double DamagePressure = (LastDamageTime >= 0.)
		? FMath::Clamp(1.0 - (Now - LastDamageTime) / 2.5, 0.0, 1.0) : 0.0;
	const float MaxHP = ASC ? ASC->GetNumericAttribute(UNGHealthSet::GetMaxHealthAttribute()) : 0.f;
	const double HealthFrac = MaxHP > 0.f
		? FMath::Clamp(ASC->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()) / MaxHP, 0.0, 1.0) : 1.0;
	const double Danger = FMath::Clamp(DamagePressure * (1.0 + 0.45 * (1.0 - HealthFrac)), 0.0, 1.0);
	const double Elevation = FMath::Clamp((TargetLoc.Z - Pawn->GetPawnViewLocation().Z - 150.0) / 450.0, 0.0, 1.0);

	if (bSafeToManeuver && (MoveState == StateStandby || MoveState == StateEscortLeader || MoveState == StateAdvanceToTarget))
	{
		const double JetpackScore = (bCanUseJetpack ? 1.0 : 0.0) * (
			0.15
			+ 0.60 * Danger
			+ 0.55 * Elevation
			+ (bLineBlocked ? 0.25 : 0.0)
			+ (TargetDist > 1400.0 ? 0.35 : 0.0)
			+ (ActiveRole == ENGAlliedRobotRole::Flanker ? 0.18 : 0.0)
			+ (ConsecutiveBurstsAtSpot >= 2 ? 0.22 : 0.0));

		const double CurvedFlankScore =
			0.18
			+ (bLineBlocked ? 0.52 : 0.0)
			+ (bTooCloseForRole ? 0.42 : 0.0)
			+ 0.38 * Danger
			+ 0.20 * FMath::Min(ConsecutiveBurstsAtSpot, 3)
			+ (Now >= NextRepositionTime ? 0.32 : 0.0)
			+ (ActiveRole == ENGAlliedRobotRole::Flanker ? 0.18 : 0.0);

		const double AdvanceScore = bOutOfEngageRange ? (0.65 + (TargetDist > MaxRoleDist ? 0.25 : 0.0)) : 0.0;

		// 1. High-value Jetpack Leap (evade fire, take high ground, or close big distance).
		if (JetpackScore >= 0.72 && JetpackScore >= CurvedFlankScore && CombatState != StateFireBurst)
		{
			const bool bFlankJump = TargetDist <= 1800.0;
			if (TryTriggerJetpack(TargetLoc, bFlankJump, bFlankJump ? TEXT("CombatFlank") : TEXT("CloseGap")))
			{
				ScheduleNextReposition(Now);
				return;
			}
		}

		// 2. Curved Flank Step (non-linear lateral arc around enemy, avoiding ally clumping).
		if (MoveState != StateAdvanceToTarget
			&& CurvedFlankScore >= 0.62
			&& (bLineBlocked || CombatState != StateFireBurst))
		{
			const float StepDist = Rng.FRandRange(420.f, 760.f);
			FVector FlankPoint;
			if (ComputeCurvedFlankPoint(*Pawn, TargetLoc, StepDist, FlankPoint))
			{
				PendingTacticalDestination = FlankPoint;
				ScheduleNextReposition(Now);
				NextBlockedRepositionTime = Now + 1.4;
				LastDiagnostic = TEXT("Step:CurvedFlank");
				PostEvent(LaneLocomotion, EvTacticalStep);
				return;
			}
			// Fallback to EQS/PlanetNav Reposition if curved point wasn't nav-projectable.
			ScheduleNextReposition(Now);
			NextBlockedRepositionTime = Now + 1.4;
			PostEvent(LaneLocomotion, EvReposition);
			return;
		}

		// 3. Tactical Advance (use curved approach waypoint instead of straight-line charge when possible).
		if (AdvanceScore >= 0.60 && MoveState != StateAdvanceToTarget)
		{
			FVector CurvedApproach;
			if (TargetDist > 550.0 && ComputeCurvedFlankPoint(*Pawn, TargetLoc, FMath::Min(680.f, static_cast<float>(TargetDist * 0.55)), CurvedApproach))
			{
				PendingTacticalDestination = CurvedApproach;
				LastDiagnostic = TEXT("Step:CurvedAdvance");
				PostEvent(LaneLocomotion, EvTacticalStep);
				return;
			}
			PostEvent(LaneLocomotion, EvNeedAdvance);
			return;
		}
	}

	if (MoveState == StateStandby && bShouldFollowLeader)
	{
		PostEvent(LaneLocomotion, EvLeaderMoved);
	}
}
