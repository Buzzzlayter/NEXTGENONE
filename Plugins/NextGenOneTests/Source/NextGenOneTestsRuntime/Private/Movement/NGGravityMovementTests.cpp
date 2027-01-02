#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "Components/BoxComponent.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Character/NGCharacterMovementComponent.h"
#include "Gameplay/Character/NGRobotPowerComponent.h"
#include "Gameplay/Gravity/NGGravitySourceComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "Gameplay/Space/NGPlayableAsteroid.h"

#if WITH_DEV_AUTOMATION_TESTS

TEST_CLASS(FNGGravityMovementTests, "NextGenOne.Movement.Gravity")
{
	FActorTestSpawner Spawner;

	TEST_METHOD(MoveAlignsCapsuleBeforeTraversingRotatedFloor)
	{
		AActor& Surface = Spawner.SpawnActor<AActor>();
		UBoxComponent* Ramp = NewObject<UBoxComponent>(&Surface);
		Surface.SetRootComponent(Ramp);
		Ramp->InitBoxExtent(FVector(500.0, 500.0, 20.0));
		Ramp->SetCollisionProfileName(TEXT("BlockAll"));
		Ramp->SetWorldRotation(FRotator(-70.0, 0.0, 0.0));
		Ramp->RegisterComponent();

		UNGRadialGravityComponent* Gravity = NewObject<UNGRadialGravityComponent>(&Surface);
		Gravity->SetWorldLocation(FVector(-100000.0, 0.0, 0.0));
		Gravity->Configure(FVector(100000.0), 0.0f, 1.0f, 100000.0);
		Gravity->RegisterComponent();

		ANextgenoneCharacter& Character = Spawner.SpawnActor<ANextgenoneCharacter>();
		Character.SetActorLocationAndRotation(FVector(140.0, 0.0, 0.0), FRotator::ZeroRotator);
		auto* Movement = CastChecked<UNGCharacterMovementComponent>(Character.GetCharacterMovement());
		Movement->bRunPhysicsWithNoController = true;
		Movement->SetMovementMode(MOVE_Falling);

		constexpr float Step = 1.0f / 60.0f;
		Movement->MoveAutonomous(Step, Step, 0, FVector::ZeroVector);
		ASSERT_THAT(IsTrue(Character.GetActorUpVector().Equals(-Movement->GetGravityDirection(), UE_KINDA_SMALL_NUMBER)));

		for (int32 MoveIndex = 2; MoveIndex <= 60 && Movement->IsFalling(); ++MoveIndex)
		{
			Movement->MoveAutonomous(MoveIndex * Step, Step, 0, FVector::ZeroVector);
		}
		ASSERT_THAT(IsTrue(Movement->IsMovingOnGround()));
		ASSERT_THAT(IsTrue(Character.GetMovementBaseObject() == Ramp));

		Movement->MaxWalkSpeed = 300.0f;
		const FVector Start = Character.GetActorLocation();
		for (int32 MoveIndex = 61; MoveIndex <= 90; ++MoveIndex)
		{
			Movement->MoveAutonomous(MoveIndex * Step, Step, 0, FVector(0.0, 0.0, -1000.0));
		}
		ASSERT_THAT(IsTrue(Movement->IsMovingOnGround()));
		ASSERT_THAT(IsTrue(Character.GetActorLocation().Z < Start.Z - 20.0));
		ASSERT_THAT(IsTrue(Character.GetActorLocation().X > Start.X + 5.0));
	}

	TEST_METHOD(ZeroGravityFlightDampsDriftAndReturnsToPlanetSurface)
	{
		AActor& Planet = Spawner.SpawnActor<AActor>();
		UBoxComponent* Surface = NewObject<UBoxComponent>(&Planet);
		Planet.SetRootComponent(Surface);
		Surface->InitBoxExtent(FVector(500.0, 500.0, 20.0));
		Surface->SetCollisionProfileName(TEXT("BlockAll"));
		Surface->RegisterComponent();

		UNGRadialGravityComponent* Gravity = NewObject<UNGRadialGravityComponent>(&Planet);
		Gravity->bZeroGravityOutside = true;
		Gravity->SetWorldLocation(FVector(0.0, 0.0, -10000.0));
		Gravity->Configure(FVector(10000.0), 0.0f, 0.35f, 400.0);
		Gravity->RegisterComponent();

		ANextgenoneCharacter& Character = Spawner.SpawnActor<ANextgenoneCharacter>();
		Character.SetActorLocationAndRotation(FVector(0.0, 0.0, 700.0), FRotator::ZeroRotator);
		auto* Movement = CastChecked<UNGCharacterMovementComponent>(Character.GetCharacterMovement());
		Movement->bRunPhysicsWithNoController = true;
		Movement->SetMovementMode(MOVE_Falling);
		Movement->Velocity = FVector(0.0, 0.0, 400.0);

		constexpr float Step = 1.0f / 60.0f;
		int32 MoveIndex = 1;
		Movement->MoveAutonomous(MoveIndex++ * Step, Step, 0, FVector::ZeroVector);
		ASSERT_THAT(IsTrue(Movement->IsZeroGravityFlightActive()));

		// Release input: inertial damper should stop outward drift instead of floating away forever.
		for (int32 i = 0; i < 60; ++i)
		{
			Movement->MoveAutonomous(MoveIndex++ * Step, Step, 0, FVector::ZeroVector);
		}
		ASSERT_THAT(IsTrue(FMath::Abs(Movement->Velocity.Z) < 10.0));

		// Steer downward in 3D toward the planet until back inside gravity and landed.
		const double PeakZ = Character.GetActorLocation().Z;
		for (int32 i = 0; i < 180 && Movement->IsFalling(); ++i)
		{
			Movement->MoveAutonomous(MoveIndex++ * Step, Step, 0, FVector(0.0, 0.0, -Movement->ZeroGravityAcceleration));
		}
		ASSERT_THAT(IsTrue(Character.GetActorLocation().Z < PeakZ - 300.0));
		ASSERT_THAT(IsTrue(Movement->IsMovingOnGround()));
		ASSERT_THAT(IsTrue(!Movement->IsZeroGravityFlightActive()));
		ASSERT_THAT(IsTrue(Character.GetMovementBaseObject() == Surface));
	}

	TEST_METHOD(AsteroidRoadSurfaceSamplingDistinguishesRutsBermsAndRock)
	{
		const FVector Radii(30000.0, 25000.0, 20000.0);
		constexpr int32 Seed = 72819;
		const double MeanRadius = (Radii.X + Radii.Y + Radii.Z) / 3.0;

		const FVector RouteForward = FVector(-0.35837, 0.93358, 0.0).GetSafeNormal();
		const FVector RouteRight(RouteForward.Y, -RouteForward.X, 0.0);
		constexpr double TestAngle = 0.25;
		FRandomStream Random(Seed);
		const double BendPhase = Random.FRandRange(-256.f, 256.f);
		const double Fade = FMath::SmoothStep(0.25, 0.86, FMath::Abs(TestAngle));
		const double Bend = Fade * (0.075 * FMath::Sin(4.0 * TestAngle + BendPhase) + 0.029 * FMath::Sin(7.0 * TestAngle - BendPhase));

		auto WorldAtLateralOffset = [&](double LateralCm)
		{
			const double Lat = Bend + LateralCm / MeanRadius;
			const FVector Up = (FVector::UpVector * FMath::Cos(TestAngle) + RouteForward * FMath::Sin(TestAngle)) * FMath::Cos(Lat)
				+ RouteRight * FMath::Sin(Lat);
			return (Up / Radii).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER * UE_DOUBLE_SMALL_NUMBER) * Radii;
		};

		ANGPlayableAsteroid& Asteroid = Spawner.SpawnActor<ANGPlayableAsteroid>();
		const FVector Origin = Asteroid.GetActorLocation();
		const FVector CenterWorld = Origin + WorldAtLateralOffset(0.0);
		const FVector RutWorld = Origin + WorldAtLateralOffset(210.0);
		const FVector BermWorld = Origin + WorldAtLateralOffset(610.0);
		const FVector OffRoadWorld = Origin + WorldAtLateralOffset(2000.0);

		const FNGPlayableAsteroidSurfaceSample CenterSample = Asteroid.SampleSurfaceAt(CenterWorld, (CenterWorld - Origin).GetSafeNormal());
		const FNGPlayableAsteroidSurfaceSample RutSample = Asteroid.SampleSurfaceAt(RutWorld, (RutWorld - Origin).GetSafeNormal());
		const FNGPlayableAsteroidSurfaceSample BermSample = Asteroid.SampleSurfaceAt(BermWorld, (BermWorld - Origin).GetSafeNormal());
		const FNGPlayableAsteroidSurfaceSample OffRoadFlatSample = Asteroid.SampleSurfaceAt(OffRoadWorld, (OffRoadWorld - Origin).GetSafeNormal());
		const FVector SteepNormal = ((OffRoadWorld - Origin).GetSafeNormal() + RouteRight * 1.2).GetSafeNormal();
		const FNGPlayableAsteroidSurfaceSample SteepRockSample = Asteroid.SampleSurfaceAt(OffRoadWorld, SteepNormal);

		ASSERT_THAT(IsTrue(CenterSample.RoadMask > 0.9f));
		ASSERT_THAT(IsTrue(RutSample.RutMask > 0.85f));
		ASSERT_THAT(IsTrue(BermSample.BermMask > 0.85f));
		ASSERT_THAT(IsTrue(OffRoadFlatSample.RoadMask < 0.05f && OffRoadFlatSample.BermMask < 0.05f));
		ASSERT_THAT(IsTrue(RutSample.TractionScale > BermSample.TractionScale + 0.2f));
		ASSERT_THAT(IsTrue(BermSample.RegolithSoftness > SteepRockSample.RegolithSoftness + 0.5f));
	}

	TEST_METHOD(RobotPowerDrainsTriggersWarningsAndRechargesFromSolar)
	{
		ANextgenoneCharacter& Character = Spawner.SpawnActor<ANextgenoneCharacter>();
		UNGRobotPowerComponent* Power = Character.RobotPower;
		ASSERT_THAT(IsNotNull(Power));
		ASSERT_THAT(IsTrue(Power->GetPowerState() == ENGRobotPowerState::Nominal));

		auto* Movement = CastChecked<UNGCharacterMovementComponent>(Character.GetCharacterMovement());
		Movement->MaxWalkSpeed = 400.f;
		Movement->SetMovementMode(MOVE_Walking);
		const float NominalMaxSpeed = Movement->GetMaxSpeed();
		ASSERT_THAT(IsTrue(NominalMaxSpeed > 100.f));

		Power->ConsumeEnergy(80.f);
		ASSERT_THAT(IsTrue(Power->GetPowerState() == ENGRobotPowerState::Low));

		Power->ConsumeEnergy(15.f);
		ASSERT_THAT(IsTrue(Power->GetPowerState() == ENGRobotPowerState::Critical));

		Power->ConsumeEnergy(10.f);
		ASSERT_THAT(IsTrue(Power->IsDepleted()));
		ASSERT_THAT(IsTrue(Movement->GetMaxSpeed() < NominalMaxSpeed * 0.6f));
		ASSERT_THAT(IsFalse(Movement->CanStartJetpack()));

		Power->NotifyExternalCharge(50.f);
		ASSERT_THAT(IsTrue(Power->IsCharging()));
		ASSERT_THAT(IsTrue(Power->GetPowerState() == ENGRobotPowerState::Nominal));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Movement->GetMaxSpeed(), NominalMaxSpeed, 1.f)));

		Power->AddHeat(100.f);
		ASSERT_THAT(IsTrue(Power->IsOverheated()));
		ASSERT_THAT(IsFalse(Movement->CanStartJetpack()));
		Power->AddHeat(-50.f);
		ASSERT_THAT(IsFalse(Power->IsOverheated()));

		FNGItemState Ejected;
		const bool bHadFirst = Power->SwapInstalledBattery(UNGInventoryItemDefinition::StaticClass(), 100.f, 100.f, Ejected);
		ASSERT_THAT(IsFalse(bHadFirst));
		ASSERT_THAT(IsTrue(Power->HasInstalledBattery()));
		Power->ConsumeEnergy(75.f);
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Power->GetEnergy(), 25.f, 0.5f)));

		FNGItemState SwappedOut;
		const bool bHadPrev = Power->SwapInstalledBattery(UNGInventoryItemDefinition::StaticClass(), 85.f, 100.f, SwappedOut);
		ASSERT_THAT(IsTrue(bHadPrev));
		ASSERT_THAT(IsTrue(SwappedOut.ItemClass == UNGInventoryItemDefinition::StaticClass()));
		ASSERT_THAT(IsTrue(SwappedOut.StatStacks.FindRef(TAG_NGBatteryCharge) == 25));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Power->GetEnergy(), 85.f, 0.5f)));
	}
};

#endif
