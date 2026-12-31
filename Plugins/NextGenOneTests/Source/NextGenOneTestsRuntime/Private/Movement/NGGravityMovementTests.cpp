#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "Components/BoxComponent.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Character/NGCharacterMovementComponent.h"
#include "Gameplay/Gravity/NGGravitySourceComponent.h"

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
};

#endif
