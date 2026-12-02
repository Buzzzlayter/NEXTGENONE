#include "Gameplay/UI/NGPawnMarkerModel.h"

#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

void UNGPawnMarkerModel::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, MovementDirection);
}

void UNGPawnMarkerModel::UpdateFromTransform(const FTransform& Transform)
{
	const FVector Position = Transform.GetLocation();
	if (Position.ContainsNaN()) return;

	const AActor* Source = GetSourceActor();
	const FVector Velocity = Source ? Source->GetVelocity() : FVector::ZeroVector;
	if (Velocity.SizeSquared2D() >= FMath::Square(10.0))
	{
		const FVector Direction = Velocity.GetSafeNormal2D();
		if (!Direction.IsZero() && !MovementDirection.Equals(Direction))
			MovementDirection = FVector_NetQuantizeNormal(Direction);
	}
	SetPosition(Position);
}

void UNGPawnMarkerModel::OnRep_MovementDirection()
{
	OnRep_WorldPosition();
}
