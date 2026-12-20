#include "Gameplay/GameModes/NGSpawnWorldSubsystem.h"

#include "Gameplay/GameModes/NGPlayerStart.h"
#include "Gameplay/Gravity/NGGravityWorldSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

bool UNGSpawnWorldSubsystem::FindSpawnTransform(const FTransform& Start, const ACharacter& Template,
	const FNGSpawnPlacement& Placement, FTransform& Result) const
{
	Result = FTransform(Start.GetRotation(), Start.GetLocation());
	if (Placement.Mode == ENGSpawnPlacementMode::ExactTransform) return true;

	const UWorld* World = GetWorld();
	const auto* Gravity = World->GetSubsystem<UNGGravityWorldSubsystem>();
	const auto* Capsule = Template.GetCapsuleComponent();
	const auto* Movement = Template.GetCharacterMovement();
	FVector Down;
	float Scale;
	if (!Gravity || !Gravity->SampleGravity(Start.GetLocation(), Down, Scale) || Scale <= 0.f || Down.IsNearlyZero())
		return Placement.Mode == ENGSpawnPlacementMode::FreeSpace;

	// Preserve the authored heading even when the start's forward axis points along gravity.
	const FQuat Frame = FQuat::FindBetweenNormals(Start.GetUnitAxis(EAxis::Z), -Down) * Start.GetRotation();
	if (Placement.Mode == ENGSpawnPlacementMode::FreeSpace)
	{
		Result.SetRotation(Frame);
		return true;
	}
	if (!Capsule || !Movement || Placement.MaxDrop <= 0.f) return false;

	const FCollisionShape Shape = Capsule->GetCollisionShape();
	const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
	const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(NGSpawnSurface), false);
	const float Clearance = .5f * (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST);
	const float Spacing = 2.f * (Shape.GetCapsuleRadius() + Clearance);

	// Sample each candidate independently on curved terrain. Stop at the first free slot.
	const int32 Rings = FMath::Clamp(Placement.SearchRings, 0, 8);
	for (int32 Ring = 0; Ring <= Rings; ++Ring)
	{
		const int32 Count = FMath::Max(1, Ring * 6);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double Angle = UE_TWO_PI * Index / Count;
			const FVector Offset = Frame.RotateVector(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0)) * (Spacing * Ring);
			const FVector Origin = Start.GetLocation() + Offset;
			FVector LocalDown;
			if (!Gravity->SampleGravity(Origin, LocalDown, Scale) || Scale <= 0.f || LocalDown.IsNearlyZero()) continue;
			const FQuat Rotation = FQuat::FindBetweenNormals(Down, LocalDown) * Frame;
			FHitResult Hit;
			if (!World->SweepSingleByChannel(Hit, Origin, Origin + LocalDown * Placement.MaxDrop,
				Rotation, Channel, Shape, Query, Response) || !Hit.IsValidBlockingHit() || Cast<APawn>(Hit.GetActor())) continue;

			float MinUp = Movement->GetWalkableFloorZ();
			if (const auto* Surface = Hit.GetComponent())
				MinUp = Surface->GetWalkableSlopeOverride().ModifyWalkableFloorZ(MinUp);
			if (FVector::DotProduct(Hit.ImpactNormal, -LocalDown) < MinUp) continue;

			const FVector Location = Hit.Location - LocalDown * Clearance;
			if (World->OverlapBlockingTestByChannel(Location, Rotation, Channel, Shape, Query, Response)) continue;
			Result = FTransform(Rotation, Location);
			return true;
		}
	}
	return false;
}
