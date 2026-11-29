#include "Gameplay/UI/NGPawnMarkerModel.h"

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

	const FVector Direction = (Position - GetPosition()).GetSafeNormal2D();
	if (!Direction.IsZero() && !MovementDirection.Equals(Direction))
		MovementDirection = FVector_NetQuantizeNormal(Direction);
	SetPosition(Position);
}

void UNGPawnMarkerModel::OnRep_MovementDirection()
{
	OnRep_WorldPosition();
}
