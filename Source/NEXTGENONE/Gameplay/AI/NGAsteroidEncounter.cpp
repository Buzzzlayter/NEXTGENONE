#include "Gameplay/AI/NGAsteroidEncounter.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/AI/NGBotCharacter.h"
#include "Gameplay/GameModes/NGPlayerStart.h"
#include "Gameplay/GameModes/NGSpawnWorldSubsystem.h"
#include "Gameplay/GameModes/NextgenoneGameMode.h"
#include "Gameplay/Space/NGPlanetNavComponent.h"
#include "Gameplay/Teams/NGTeamComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "TimerManager.h"

namespace
{
	void BuildLocalFrame(const FVector& Origin, const FVector& DesiredForward, const UNGPlanetNavComponent* PlanetNav,
		FVector& OutUp, FVector& OutForward, FVector& OutRight)
	{
		OutUp = PlanetNav
			? (Origin - PlanetNav->GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)
			: FVector::UpVector;
		OutForward = FVector::VectorPlaneProject(DesiredForward, OutUp).GetSafeNormal();
		if (OutForward.IsNearlyZero())
		{
			OutForward = FVector::CrossProduct(OutUp, FMath::Abs(OutUp.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
		}
		OutRight = FVector::CrossProduct(OutUp, OutForward).GetSafeNormal();
	}

	float ComputeCompanionAngleDegrees(int32 Index, int32 Count)
	{
		if (Count <= 1) return 150.f;
		if (Count == 2) return Index == 0 ? -135.f : 135.f;
		const float Alpha = static_cast<float>(Index) / static_cast<float>(Count - 1);
		return FMath::Lerp(-145.f, 145.f, Alpha);
	}
}

ANGAsteroidEncounter::ANGAsteroidEncounter()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
}

void ANGAsteroidEncounter::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority() || !bAutoSpawnOnPlayerReady) return;

	TryAutoSpawn();
	if (!bEncounterSpawned && GetWorld())
	{
		GetWorldTimerManager().SetTimer(RetryTimer, this, &ThisClass::TryAutoSpawn, 0.5f, true);
	}
}

void ANGAsteroidEncounter::EndPlay(EEndPlayReason::Type Reason)
{
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(RetryTimer);
	}
	Super::EndPlay(Reason);
}

void ANGAsteroidEncounter::TryAutoSpawn()
{
	if (bEncounterSpawned || !HasAuthority())
	{
		if (GetWorld()) GetWorldTimerManager().ClearTimer(RetryTimer);
		return;
	}
	APawn* PlayerPawn = FindReadyPlayerPawn();
	if (!PlayerPawn) return;

	if (SpawnEncounterForPawn(PlayerPawn) && GetWorld())
	{
		GetWorldTimerManager().ClearTimer(RetryTimer);
	}
}

APawn* ANGAsteroidEncounter::FindReadyPlayerPawn() const
{
	const UWorld* World = GetWorld();
	if (!World) return nullptr;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!IsValid(Pawn)) continue;
		const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
		if (ASC && (ASC->GetAvatarActor() != Pawn || ASC->HasMatchingGameplayTag(TAG_NGDead))) continue;
		return Pawn;
	}
	return nullptr;
}

FName ANGAsteroidEncounter::ResolveCompanionTeam(const APawn& PlayerPawn) const
{
	if (!CompanionTeamName.IsNone()) return CompanionTeamName;
	if (const auto* Team = UNGTeamComponent::Find(&PlayerPawn); Team && !Team->GetTeamName().IsNone())
		return Team->GetTeamName();
	if (const UWorld* World = GetWorld())
	{
		if (const auto* GameMode = World->GetAuthGameMode<ANextgenoneGameMode>();
			GameMode && !GameMode->GetDefaultPlayerTeamName().IsNone())
		{
			return GameMode->GetDefaultPlayerTeamName();
		}
	}
	return TEXT("Players");
}

bool ANGAsteroidEncounter::ComputeSurfaceTransform(const FVector& SurfacePoint, const FVector& FacingDirection,
	const UNGPlanetNavComponent* PlanetNav, const ANGBotCharacter& Template, FTransform& OutTransform) const
{
	FVector Up, Forward, Right;
	BuildLocalFrame(SurfacePoint, FacingDirection, PlanetNav, Up, Forward, Right);
	const FQuat BaseRotation = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
	const float HalfHeight = Template.GetCapsuleComponent() ? Template.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;

	const FTransform ProbeStart(BaseRotation, SurfacePoint + Up * (HalfHeight + 120.f));
	FNGSpawnPlacement Placement;
	Placement.Mode = ENGSpawnPlacementMode::GravitySurface;
	Placement.MaxDrop = 600.f;
	Placement.SearchRings = 3;

	if (const UWorld* World = GetWorld())
	{
		if (const auto* Spawns = World->GetSubsystem<UNGSpawnWorldSubsystem>())
		{
			if (Spawns->FindSpawnTransform(ProbeStart, Template, Placement, OutTransform))
			{
				return true;
			}
		}
	}

	OutTransform = FTransform(BaseRotation, SurfacePoint + Up * (HalfHeight + 4.f));
	return true;
}

ANGBotCharacter* ANGAsteroidEncounter::SpawnBotAt(TSubclassOf<ANGBotCharacter> BotClass, const FTransform& Transform,
	FName TeamName, bool bEscort, APawn* Leader, float EscortAngleDeg, const FVector& PatrolAnchor)
{
	UWorld* World = GetWorld();
	if (!World || !BotClass) return nullptr;

	ANGBotCharacter* Bot = World->SpawnActorDeferred<ANGBotCharacter>(
		BotClass, Transform, this, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Bot) return nullptr;

	if (!TeamName.IsNone()) Bot->SetInitialTeamName(TeamName);
	Bot->bEscortTeamLeader = bEscort;
	if (bEscort)
	{
		Bot->SetEscortLeader(Leader);
		Bot->EscortDistance = CompanionEscortDistance;
		Bot->EscortAngleDegrees = EscortAngleDeg;
		Bot->EscortLeashDistance = CompanionLeashDistance;
		Bot->PatrolRadius = 0.f;
	}
	else
	{
		Bot->PatrolRadius = GangPatrolRadius;
		Bot->SetPatrolAnchor(PatrolAnchor);
	}

	Bot->FinishSpawning(Transform);
	if (IsValid(Bot) && !Bot->GetController())
	{
		Bot->SpawnDefaultController();
	}
	return Bot;
}

bool ANGAsteroidEncounter::SpawnEncounterForPawn(APawn* PlayerPawn)
{
	if (!HasAuthority() || bEncounterSpawned || !IsValid(PlayerPawn)) return false;
	UWorld* World = GetWorld();
	if (!World) return false;

	const auto* PlanetNavSubsystem = World->GetSubsystem<UNGPlanetNavSubsystem>();
	const FVector PlayerLocation = PlayerPawn->GetActorLocation();
	const UNGPlanetNavComponent* PlanetNav = PlanetNavSubsystem ? PlanetNavSubsystem->FindNavForLocation(PlayerLocation) : nullptr;

	FVector Up, Forward, Right;
	BuildLocalFrame(PlayerLocation, PlayerPawn->GetActorForwardVector(), PlanetNav, Up, Forward, Right);

	const FName ResolvedCompanionTeam = ResolveCompanionTeam(*PlayerPawn);
	if (auto* PlayerTeam = UNGTeamComponent::Find(PlayerPawn); PlayerTeam && PlayerTeam->GetTeamName().IsNone())
	{
		PlayerTeam->SetTeamName(ResolvedCompanionTeam);
	}

	int32 TotalSpawned = 0;

	const int32 ClampedCompanions = FMath::Clamp(CompanionCount, 0, 16);
	if (CompanionBotClass && ClampedCompanions > 0)
	{
		const ANGBotCharacter* Template = CompanionBotClass->GetDefaultObject<ANGBotCharacter>();
		const float SpawnDist = FMath::Max(150.f, CompanionSpawnRadius);
		for (int32 Index = 0; Index < ClampedCompanions; ++Index)
		{
			const float AngleDeg = ComputeCompanionAngleDegrees(Index, ClampedCompanions);
			const float AngleRad = FMath::DegreesToRadians(AngleDeg);
			FVector SlotPoint = PlayerLocation + (Forward * FMath::Cos(AngleRad) + Right * FMath::Sin(AngleRad)) * SpawnDist;
			if (PlanetNav)
			{
				FVector Projected, Normal;
				if (PlanetNav->ProjectPoint(SlotPoint, Projected, Normal, 5))
					SlotPoint = Projected;
			}
			FTransform SpawnTransform;
			if (Template && ComputeSurfaceTransform(SlotPoint, Forward, PlanetNav, *Template, SpawnTransform))
			{
				if (ANGBotCharacter* Companion = SpawnBotAt(CompanionBotClass, SpawnTransform,
					ResolvedCompanionTeam, true, PlayerPawn, AngleDeg, FVector::ZeroVector))
				{
					SpawnedCompanions.Add(Companion);
					++TotalSpawned;
				}
			}
		}
	}

	const int32 ClampedGang = FMath::Clamp(GangCount, 0, 24);
	if (GangBotClass && ClampedGang > 0)
	{
		const ANGBotCharacter* Template = GangBotClass->GetDefaultObject<ANGBotCharacter>();
		FVector GangCenter = bUseFixedGangLocation
			? GetActorLocation()
			: PlayerLocation + Forward * FMath::Max(400.f, GangEncounterDistance);

		if (PlanetNav)
		{
			if (!bUseFixedGangLocation)
			{
				const FVector Center = PlanetNav->GetPlanetCenter();
				const FVector Radial = PlayerLocation - Center;
				const double SurfaceRadius = FMath::Max(1000.0, Radial.Size());
				const double ArcAngle = static_cast<double>(FMath::Max(400.f, GangEncounterDistance)) / SurfaceRadius;
				const FVector RotatedRadial = FQuat(Right, ArcAngle).RotateVector(Radial);
				GangCenter = Center + RotatedRadial;
			}
			FVector Projected, Normal;
			if (PlanetNav->ProjectPoint(GangCenter, Projected, Normal, 6))
			{
				GangCenter = Projected;
			}
			else if (!bUseFixedGangLocation)
			{
				FVector RandomPoint;
				if (PlanetNav->FindRandomReachablePoint(PlayerLocation, GangEncounterDistance * 0.6f, GangEncounterDistance * 1.25f, RandomPoint, 16))
				{
					GangCenter = RandomPoint;
				}
			}
		}

		FVector GangUp, GangForward, GangRight;
		BuildLocalFrame(GangCenter, PlayerLocation - GangCenter, PlanetNav, GangUp, GangForward, GangRight);
		const float Spread = FMath::Max(150.f, GangSpreadRadius);

		for (int32 Index = 0; Index < ClampedGang; ++Index)
		{
			const float Angle = ClampedGang > 1
				? (UE_TWO_PI * static_cast<float>(Index) / static_cast<float>(ClampedGang))
				: 0.f;
			const float Radius = ClampedGang > 1 ? Spread : 0.f;
			FVector MemberPoint = GangCenter + (GangForward * FMath::Cos(Angle) + GangRight * FMath::Sin(Angle)) * Radius;
			if (PlanetNav)
			{
				FVector Projected, Normal;
				if (PlanetNav->ProjectPoint(MemberPoint, Projected, Normal, 4))
					MemberPoint = Projected;
			}
			FTransform SpawnTransform;
			if (Template && ComputeSurfaceTransform(MemberPoint, GangForward, PlanetNav, *Template, SpawnTransform))
			{
				if (ANGBotCharacter* Raider = SpawnBotAt(GangBotClass, SpawnTransform,
					GangTeamName, false, nullptr, 0.f, GangCenter))
				{
					SpawnedGang.Add(Raider);
					++TotalSpawned;
				}
			}
		}
	}

	bEncounterSpawned = TotalSpawned > 0;
	return bEncounterSpawned;
}
