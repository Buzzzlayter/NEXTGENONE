#include "Gameplay/AI/States/NGAIMoveState.h"

#include "Gameplay/AI/NGAIController.h"
#include "Gameplay/AI/NGBotCharacter.h"
#include "Gameplay/AI/Memory/NGAIMemoryComponent.h"
#include "Gameplay/Space/NGPlanetNavComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<float> CVarPlanetNavAvoidanceWeight(
		TEXT("ng.PlanetNav.AvoidanceWeight"),
		1.0f,
		TEXT("Tangent-plane local avoidance weight for AI moving on NGPlanetNavComponent (0=off)."),
		ECVF_Default);

	FVector ComputeTangentAvoidance(const APawn& SelfPawn, const FVector& Feet, const FVector& Up, const FVector& DesiredDir)
	{
		const float Weight = CVarPlanetNavAvoidanceWeight.GetValueOnGameThread();
		if (Weight <= KINDA_SMALL_NUMBER) return FVector::ZeroVector;

		const UWorld* World = SelfPawn.GetWorld();
		if (!World) return FVector::ZeroVector;

		constexpr double AvoidRadius = 220.0;
		constexpr double AvoidRadiusSq = AvoidRadius * AvoidRadius;
		const FVector Right = FVector::CrossProduct(Up, DesiredDir).GetSafeNormal();
		FVector Avoidance = FVector::ZeroVector;

		for (TActorIterator<APawn> It(World); It; ++It)
		{
			const APawn* Other = *It;
			if (!IsValid(Other) || Other == &SelfPawn || Other->IsHidden()) continue;

			const FVector OtherFeet = [&]()
			{
				if (const auto* OtherChar = Cast<ACharacter>(Other))
				{
					if (const auto* OtherMove = OtherChar->GetCharacterMovement())
					{
						return OtherMove->GetActorFeetLocation();
					}
				}
				return Other->GetActorLocation();
			}();

			const FVector Delta = Feet - OtherFeet;
			// Ignore pawns far above/below along gravity axis (e.g., jetpacking overhead).
			if (FMath::Abs(FVector::DotProduct(Delta, Up)) > 240.0) continue;

			const FVector Away = FVector::VectorPlaneProject(Delta, Up);
			const double DistSq = Away.SizeSquared();
			if (DistSq >= AvoidRadiusSq) continue;

			const double Dist = FMath::Sqrt(DistSq);
			const FVector AwayDir = Dist > 1.0 ? (Away / Dist) : Right;
			const double Falloff = 1.0 - (Dist / AvoidRadius);
			const double Strength = Falloff * Falloff;

			// Smooth radial separation.
			Avoidance += AwayDir * (Strength * 1.45);

			// Tangential sidestep when another pawn is directly ahead to prevent head-on deadlocks.
			const double AheadDot = FVector::DotProduct(DesiredDir, -AwayDir);
			if (AheadDot > 0.2 && !Right.IsNearlyZero())
			{
				const double SideDot = FVector::DotProduct(AwayDir, Right);
				const double SideSign = FMath::Abs(SideDot) > 0.15
					? (SideDot >= 0.0 ? 1.0 : -1.0)
					: (SelfPawn.GetUniqueID() < Other->GetUniqueID() ? 1.0 : -1.0);
				Avoidance += Right * (SideSign * Strength * AheadDot * 1.25);
			}
		}

		return FVector::VectorPlaneProject(Avoidance * Weight, Up).GetClampedToMaxSize(1.8f);
	}

	FVector GetPawnFeetLocation(const APawn& Pawn)
	{
		if (const auto* Character = Cast<ACharacter>(&Pawn))
		{
			if (const auto* Movement = Character->GetCharacterMovement())
			{
				return Movement->GetActorFeetLocation();
			}
		}
		return Pawn.GetActorLocation();
	}
}

bool UNGAIMoveState::ResolveEscortSlot(const ANGBotCharacter& Bot, const APawn& Leader, FVector& OutGoal) const
{
	const FVector LeaderLoc = GetPawnFeetLocation(Leader);
	const float Distance = FMath::Max(150.f, Bot.GetEscortDistance());
	const float AngleRad = FMath::DegreesToRadians(Bot.GetEscortAngleDegrees());

	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(LeaderLoc))
			{
				const FVector Up = (LeaderLoc - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				FVector Forward = FVector::VectorPlaneProject(Leader.GetActorForwardVector(), Up).GetSafeNormal();
				if (Forward.IsNearlyZero())
					Forward = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
				const FVector Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();
				const FVector Candidate = LeaderLoc + (Forward * FMath::Cos(AngleRad) + Right * FMath::Sin(AngleRad)) * Distance;
				FVector Projected, Normal;
				if (PlanetNav->ProjectPoint(Candidate, Projected, Normal, 4))
				{
					OutGoal = Projected;
					return true;
				}
				if (PlanetNav->ProjectPoint(LeaderLoc, Projected, Normal, 4))
				{
					OutGoal = Projected;
					return true;
				}
				return false;
			}
		}
	}

	const FVector Forward = FVector::VectorPlaneProject(Leader.GetActorForwardVector(), FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
	const FVector Candidate = LeaderLoc + (Forward * FMath::Cos(AngleRad) + Right * FMath::Sin(AngleRad)) * Distance;
	if (auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		if (const auto* NavData = Navigation->GetNavDataForProps(Bot.GetNavAgentPropertiesRef(), LeaderLoc))
		{
			FNavLocation Projected;
			if (Navigation->ProjectPointToNavigation(Candidate, Projected, FVector(200.f, 200.f, 500.f), NavData))
			{
				OutGoal = Projected.Location;
				return true;
			}
		}
	}
	OutGoal = Candidate;
	return !OutGoal.ContainsNaN();
}

bool UNGAIMoveState::ResolvePatrolPoint(const ANGBotCharacter& Bot, FVector& OutGoal) const
{
	const float Radius = Bot.GetPatrolRadius();
	if (!FMath::IsFinite(Radius) || Radius <= 100.f) return false;
	const FVector Anchor = Bot.GetPatrolAnchor();
	const FVector Feet = GetPawnFeetLocation(Bot);

	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(Feet))
			{
				return PlanetNav->FindRandomReachablePoint(Anchor, FMath::Min(200.f, Radius * 0.4f), Radius, OutGoal, 12);
			}
		}
	}

	if (auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		if (auto* NavData = Navigation->GetNavDataForProps(Bot.GetNavAgentPropertiesRef(), Anchor))
		{
			FNavLocation RandomPoint;
			if (Navigation->GetRandomReachablePointInRadius(Anchor, Radius, RandomPoint, NavData))
			{
				OutGoal = RandomPoint.Location;
				return true;
			}
		}
	}
	return false;
}

bool UNGAIMoveState::ResolveDestination(FVector& Goal, bool& bOutFollowingLeader) const
{
	bOutFollowingLeader = false;
	if (DestinationType == ENGAIMoveDestination::Point)
	{
		Goal = bRelativeToPawn ? ExpectedPawn->GetActorTransform().TransformPosition(Destination) : Destination;
		return !Goal.ContainsNaN();
	}

	const auto* Bot = Cast<ANGBotCharacter>(ExpectedPawn.Get());
	if (DestinationType == ENGAIMoveDestination::FollowLeader)
	{
		const APawn* Leader = Bot ? Bot->ResolveEscortLeader() : nullptr;
		if (!Leader || !ResolveEscortSlot(*Bot, *Leader, Goal)) return false;
		bOutFollowingLeader = true;
		return true;
	}

	const auto* Target = ActionController->GetMemory()->GetTarget();
	if (DestinationType == ENGAIMoveDestination::LastKnownTarget)
	{
		if (Bot && Bot->ShouldEscortLeader())
		{
			if (const APawn* Leader = Bot->ResolveEscortLeader())
			{
				const double LeaderDist = FVector::Dist(ExpectedPawn->GetActorLocation(), Leader->GetActorLocation());
				if (LeaderDist > Bot->GetEscortLeashDistance())
				{
					if (ResolveEscortSlot(*Bot, *Leader, Goal))
					{
						bOutFollowingLeader = true;
						return true;
					}
				}
			}
		}
		if (Target)
		{
			Goal = Target->GetKnownLocation();
			return !Goal.ContainsNaN();
		}
		if (Bot && Bot->ShouldEscortLeader())
		{
			if (const APawn* Leader = Bot->ResolveEscortLeader(); Leader && ResolveEscortSlot(*Bot, *Leader, Goal))
			{
				const float IdleTolerance = FMath::Max(AcceptanceRadius, 150.f);
				if (FVector::DistSquared(GetPawnFeetLocation(*ExpectedPawn), Goal) <= FMath::Square(IdleTolerance))
					return false;
				bOutFollowingLeader = true;
				return true;
			}
			return false;
		}
		if (Bot && Bot->GetPatrolRadius() > 0.f)
		{
			return ResolvePatrolPoint(*Bot, Goal);
		}
		return false;
	}
	if (!Target) return false;
	if (DestinationType != ENGAIMoveDestination::Reposition
		|| !FMath::IsFinite(MinTargetDistance) || MinTargetDistance < 100.f
		|| !FMath::IsFinite(MaxTargetDistance) || MaxTargetDistance < MinTargetDistance
		|| !FMath::IsFinite(MinMoveDistance) || MinMoveDistance < 0.f) return false;

	const FVector Center = Target->GetKnownLocation();
	const FVector PawnLocation = ExpectedPawn->GetActorLocation();

	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(PawnLocation))
			{
				const FVector Up = (Center - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				const FVector TangentA = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
				const FVector TangentB = FVector::CrossProduct(Up, TangentA).GetSafeNormal();
				for (int32 Attempt = 0; Attempt < 12; ++Attempt)
				{
					const float Angle = FMath::FRandRange(-PI, PI);
					const float Radius = FMath::FRandRange(MinTargetDistance, MaxTargetDistance);
					const FVector Candidate = Center + (TangentA * FMath::Cos(Angle) + TangentB * FMath::Sin(Angle)) * Radius;
					FVector Projected, Normal;
					if (!PlanetNav->ProjectPoint(Candidate, Projected, Normal, 2)) continue;
					const double TargetDistance = FVector::Dist(Center, Projected);
					if (TargetDistance < MinTargetDistance || TargetDistance > MaxTargetDistance
						|| FVector::Dist(PawnLocation, Projected) < MinMoveDistance) continue;
					Goal = Projected;
					return true;
				}
				TArray<TPair<FVector, float>> TacticalPoints;
				PlanetNav->FindTacticalPoints(PawnLocation, Center, true, MinTargetDistance, MaxTargetDistance, 4, TacticalPoints);
				for (const auto& Point : TacticalPoints)
				{
					if (FVector::Dist(PawnLocation, Point.Key) >= MinMoveDistance)
					{
						Goal = Point.Key;
						return true;
					}
				}
				return false;
			}
		}
	}

	auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation) return false;
	const auto* NavData = Navigation->GetNavDataForProps(ExpectedPawn->GetNavAgentPropertiesRef(), PawnLocation);
	if (!NavData) return false;
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const float Angle = FMath::FRandRange(-PI, PI);
		const float Radius = FMath::FRandRange(MinTargetDistance, MaxTargetDistance);
		const FVector Candidate = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius;
		FNavLocation Projected;
		if (!Navigation->ProjectPointToNavigation(Candidate, Projected, FVector(100.f, 100.f, 500.f), NavData)) continue;
		const float TargetDistance = FVector::Dist2D(Center, Projected.Location);
		if (TargetDistance < MinTargetDistance || TargetDistance > MaxTargetDistance
			|| FVector::Dist2D(PawnLocation, Projected.Location) < MinMoveDistance) continue;
		Goal = Projected.Location;
		return true;
	}
	return false;
}

void UNGAIMoveState::StartAction()
{
	if ((DestinationType == ENGAIMoveDestination::Point && Destination.ContainsNaN())
		|| !FMath::IsFinite(AcceptanceRadius) || AcceptanceRadius < 0.f)
	{ FinishAction(ENGAIActionResult::Failed, TEXT("Invalid move configuration")); return; }
	FVector Goal;
	bool bFollow = false;
	if (!ResolveDestination(Goal, bFollow))
	{ FinishAction(ENGAIActionResult::Failed, TEXT("No move destination")); return; }
	bFollowingLeader = bFollow;
	if (bFollowingLeader)
	{
		const auto* Bot = Cast<ANGBotCharacter>(ExpectedPawn.Get());
		ActiveFollowLeader = Bot ? Bot->ResolveEscortLeader() : nullptr;
	}
	FollowRepathTimer = 0.f;

	if (const UWorld* World = GetWorld())
	{
		if (const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			const FVector Feet = GetPawnFeetLocation(*ExpectedPawn);
			if (const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem->FindNavForLocation(Feet))
			{
				const FVector Up = (Feet - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				if (FVector::VectorPlaneProject(Goal - Feet, Up).SizeSquared() <= FMath::Square(FMath::Max(AcceptanceRadius, 60.f)))
				{
					FinishAction(ENGAIActionResult::Succeeded, TEXT("Already at goal"));
					return;
				}
				if (!PlanetNav->FindPath(Feet, Goal, PlanetWaypoints) || PlanetWaypoints.IsEmpty())
				{
					FinishAction(ENGAIActionResult::Failed, TEXT("No planetary path"));
					return;
				}
				ActivePlanetNav = PlanetNav;
				PlanetGoal = Goal;
				LastProgressLocation = Feet;
				CurrentWaypointIndex = 0;
				StuckTimer = 0.f;
				bUsingPlanetNav = true;
				bRepathedOnce = false;
				return;
			}
		}
	}

	FAIMoveRequest Request(Goal);
	Request.SetAcceptanceRadius(AcceptanceRadius);
	Request.SetUsePathfinding(true);
	Request.SetAllowPartialPath(false);
	Request.SetProjectGoalLocation(true);
	const auto MoveResult = ActionController->MoveTo(Request);
	if (!bRunning) return;
	if (MoveResult.Code == EPathFollowingRequestResult::AlreadyAtGoal)
	{ FinishAction(ENGAIActionResult::Succeeded, TEXT("Already at goal")); return; }
	if (MoveResult.Code != EPathFollowingRequestResult::RequestSuccessful)
	{ FinishAction(ENGAIActionResult::Failed, TEXT("Move request rejected")); return; }
	MoveRequestID = MoveResult.MoveId;
	PathFollowing = ActionController->GetPathFollowingComponent();
	if (!PathFollowing.IsValid()) { FinishAction(ENGAIActionResult::Failed, TEXT("No path following")); return; }
	const uint64 StartedRun = RunSerial;
	MoveFinishedHandle = PathFollowing->OnRequestFinished.AddWeakLambda(this, [this, StartedRun](FAIRequestID RequestID, const FPathFollowingResult& PathResult)
	{
		if (!IsCurrentRun(StartedRun) || RequestID != MoveRequestID) return;
		const auto Outcome = PathResult.Code == EPathFollowingResult::Success ? ENGAIActionResult::Succeeded
			: PathResult.Code == EPathFollowingResult::Aborted ? ENGAIActionResult::Aborted : ENGAIActionResult::Failed;
		FinishAction(Outcome, TEXT("Path following completed"));
	});
}

void UNGAIMoveState::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bUsingPlanetNav || !IsCurrentRun(RunSerial)) return;

	const UNGPlanetNavComponent* PlanetNav = ActivePlanetNav.Get();
	APawn* Pawn = ExpectedPawn.Get();
	if (!PlanetNav || !PlanetNav->IsBuilt() || !Pawn)
	{
		FinishAction(ENGAIActionResult::Failed, TEXT("Planetary navigation unavailable"));
		return;
	}

	const FVector Feet = GetPawnFeetLocation(*Pawn);
	const FVector Up = (Feet - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);

	if (bFollowingLeader)
	{
		const auto* Bot = Cast<ANGBotCharacter>(Pawn);
		const APawn* Leader = ActiveFollowLeader.Get();
		if (!Leader && Bot) Leader = Bot->ResolveEscortLeader();
		if (ActionController.IsValid() && ActionController->GetMemory() && ActionController->GetMemory()->GetTarget()
			&& (!Leader || !Bot || FVector::Dist(Pawn->GetActorLocation(), Leader->GetActorLocation()) <= Bot->GetEscortLeashDistance()))
		{
			FinishAction(ENGAIActionResult::Succeeded, TEXT("Escort interrupted for combat"));
			return;
		}
		FollowRepathTimer += DeltaTime;
		if (FollowRepathTimer >= 0.5f && Bot && Leader)
		{
			FollowRepathTimer = 0.f;
			FVector UpdatedGoal;
			if (ResolveEscortSlot(*Bot, *Leader, UpdatedGoal)
				&& FVector::DistSquared(UpdatedGoal, PlanetGoal) > FMath::Square(220.f))
			{
				TArray<FVector> NewWaypoints;
				if (PlanetNav->FindPath(Feet, UpdatedGoal, NewWaypoints) && !NewWaypoints.IsEmpty())
				{
					PlanetWaypoints = MoveTemp(NewWaypoints);
					PlanetGoal = UpdatedGoal;
					CurrentWaypointIndex = 0;
					StuckTimer = 0.f;
					LastProgressLocation = Feet;
				}
			}
		}
	}

	while (CurrentWaypointIndex < PlanetWaypoints.Num())
	{
		const bool bLastWaypoint = (CurrentWaypointIndex == PlanetWaypoints.Num() - 1);
		const float WaypointTolerance = bLastWaypoint ? FMath::Max(AcceptanceRadius, 60.f) : FMath::Max(AcceptanceRadius, 160.f);
		const FVector PlanarOffset = FVector::VectorPlaneProject(PlanetWaypoints[CurrentWaypointIndex] - Feet, Up);
		if (PlanarOffset.SizeSquared() <= FMath::Square(WaypointTolerance))
		{
			++CurrentWaypointIndex;
		}
		else
		{
			break;
		}
	}

	if (CurrentWaypointIndex >= PlanetWaypoints.Num())
	{
		FinishAction(ENGAIActionResult::Succeeded, TEXT("Planetary path completed"));
		return;
	}

	if (FVector::DistSquared(Feet, LastProgressLocation) > FMath::Square(60.f))
	{
		LastProgressLocation = Feet;
		StuckTimer = 0.f;
	}
	else
	{
		StuckTimer += DeltaTime;
		if (StuckTimer >= 2.f)
		{
			if (!bRepathedOnce && PlanetNav->FindPath(Feet, PlanetGoal, PlanetWaypoints) && !PlanetWaypoints.IsEmpty())
			{
				bRepathedOnce = true;
				CurrentWaypointIndex = 0;
				StuckTimer = 0.f;
				LastProgressLocation = Feet;
			}
			else
			{
				FinishAction(ENGAIActionResult::Failed, TEXT("Stuck on planetary path"));
				return;
			}
		}
	}

	const FVector BaseDir = FVector::VectorPlaneProject(PlanetWaypoints[CurrentWaypointIndex] - Feet, Up).GetSafeNormal();
	if (!BaseDir.IsNearlyZero())
	{
		const FVector Avoidance = ComputeTangentAvoidance(*Pawn, Feet, Up, BaseDir);
		const FVector SteerDir = FVector::VectorPlaneProject(BaseDir + Avoidance, Up).GetSafeNormal();
		Pawn->AddMovementInput(SteerDir.IsNearlyZero() ? BaseDir : SteerDir, 1.f);
	}
}

void UNGAIMoveState::ReleaseActionResources()
{
	if (auto* Following = PathFollowing.Get())
	{
		Following->OnRequestFinished.Remove(MoveFinishedHandle);
		if (MoveRequestID.IsValid() && Following->GetCurrentRequestId() == MoveRequestID)
			Following->AbortMove(*this, FPathFollowingResultFlags::OwnerFinished, MoveRequestID);
	}
	PathFollowing.Reset(); MoveFinishedHandle.Reset(); MoveRequestID = FAIRequestID::InvalidRequest;
	ActivePlanetNav.Reset(); ActiveFollowLeader.Reset(); PlanetWaypoints.Reset();
	CurrentWaypointIndex = 0; StuckTimer = 0.f; FollowRepathTimer = 0.f;
	bUsingPlanetNav = false; bRepathedOnce = false; bFollowingLeader = false;
}
