#include "Gameplay/Gravity/NGGravityWorldSubsystem.h"

#include "Gameplay/Gravity/NGGravitySourceComponent.h"

void UNGGravityWorldSubsystem::RegisterSource(UNGGravitySourceComponent* Source)
{
	if (IsValid(Source) && Source->GetWorld() == GetWorld())
	{
		Sources.AddUnique(Source);
	}
}

void UNGGravityWorldSubsystem::UnregisterSource(UNGGravitySourceComponent* Source)
{
	Sources.RemoveAllSwap([Source](const auto& Entry) { return !Entry.IsValid() || Entry.Get() == Source; });
}

bool UNGGravityWorldSubsystem::SampleGravity(const FVector& Position, FVector& OutDirection, float& OutScale) const
{
	OutDirection = FVector::ZeroVector;
	OutScale = 0.f;
	bool bZeroGravityOutside = false;
	const UNGGravitySourceComponent* Best = nullptr;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	for (const auto& Entry : Sources)
	{
		const UNGGravitySourceComponent* Source = Entry.Get();
		if (!Source) continue;
		bZeroGravityOutside |= Source->bZeroGravityOutside;
		if (Best && Source->Priority < Best->Priority) continue;

		const double DistanceSquared = FVector::DistSquared(Position, Source->GetComponentLocation());
		if (Best && Source->Priority == Best->Priority && DistanceSquared >= BestDistanceSquared) continue;

		FVector Direction;
		float Scale;
		if (!Source->SampleGravity(Position, Direction, Scale)) continue;
		Best = Source;
		BestDistanceSquared = DistanceSquared;
		OutDirection = Direction;
		OutScale = Scale;
	}
	return Best != nullptr || bZeroGravityOutside;
}
