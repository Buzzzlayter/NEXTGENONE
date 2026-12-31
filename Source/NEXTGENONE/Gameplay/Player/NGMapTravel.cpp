#include "Gameplay/Player/NextgenonePlayerController.h"

#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Space/NGPlayableAsteroid.h"

namespace
{
	bool LandOnAsteroid(ANextgenoneCharacter& Traveler, const ANGPlayableAsteroid& Target)
	{
		auto* Capsule = Traveler.GetCapsuleComponent();
		auto* Movement = Traveler.GetCharacterMovement();
		if (!Capsule || !Movement || Movement->MovementMode == MOVE_None || Traveler.IsDead()) return false;

		const FVector Center = Target.GetActorLocation();
		const double Radius = Target.GetExclusionRadius();
		if (FVector::DistSquared(Traveler.GetActorLocation(), Center) <= FMath::Square(Radius)) return false;

		const FCollisionQueryParams Query(SCENE_QUERY_STAT(AsteroidLanding), false, &Traveler);
		UWorld* World = Traveler.GetWorld();
		for (int32 Attempt = 0; Attempt < 9; ++Attempt)
		{
			const double Angle = Attempt * UE_DOUBLE_PI / 4.0;
			const double Spread = Attempt == 0 ? 0.0 : 0.06;
			const FVector Up = FVector(Spread * FMath::Cos(Angle), Spread * FMath::Sin(Angle), 1).GetSafeNormal();
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Center + Up * Radius, Center, ECC_Pawn, Query)
				|| Hit.GetActor() != &Target || FVector::DotProduct(Hit.ImpactNormal, Up) < 0.8) continue;

			const FVector Landing = Hit.ImpactPoint + Up * (Capsule->GetScaledCapsuleHalfHeight() + 24);
			const FQuat Facing = FRotationMatrix::MakeFromZX(Up, Traveler.GetActorForwardVector()).ToQuat();
			if (World->OverlapBlockingTestByProfile(Landing, Facing, Capsule->GetCollisionProfileName(), Capsule->GetCollisionShape(), Query))
				continue;

			if (!Traveler.TeleportTo(Landing, Facing.Rotator(), false, true)) continue;
			Traveler.SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
			Movement->StopMovementImmediately();
			Movement->ClearAccumulatedForces();
			Movement->SetGravityDirection(-Up);
			Movement->SetMovementMode(MOVE_Falling);
			Traveler.ForceNetUpdate();
			return true;
		}
		return false;
	}
}

void ANextgenonePlayerController::ServerJumpToAsteroid_Implementation(FVector_NetQuantize DestinationCenter)
{
	auto* Traveler = Cast<ANextgenoneCharacter>(GetPawn());
	const double Now = GetWorld()->GetTimeSeconds();
	bool bLanded = false;
	if (Traveler && Now >= NextJumpTime && !DestinationCenter.ContainsNaN())
	{
		NextJumpTime = Now + 1.0;
		for (TActorIterator<ANGPlayableAsteroid> It(GetWorld()); It; ++It)
		{
			if (!It->GetActorLocation().Equals(DestinationCenter, 1.0)) continue;
			bLanded = LandOnAsteroid(*Traveler, **It);
			break;
		}
	}
	ClientJumpResult(bLanded);
}

void ANextgenonePlayerController::ClientJumpResult_Implementation(bool bSuccess)
{
	OnJumpResult.Broadcast(bSuccess);
}
