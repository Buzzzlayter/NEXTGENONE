#include "Gameplay/Gravity/NGGravitySourceComponent.h"

#include "Gameplay/Gravity/NGGravityWorldSubsystem.h"
#include "Engine/World.h"

void UNGGravitySourceComponent::OnRegister()
{
	Super::OnRegister();
	if (UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		if (UNGGravityWorldSubsystem* GravitySubsystem = World->GetSubsystem<UNGGravityWorldSubsystem>())
		{
			GravitySubsystem->RegisterSource(this);
		}
	}
}

void UNGGravitySourceComponent::OnUnregister()
{
	if (UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		if (UNGGravityWorldSubsystem* GravitySubsystem = World->GetSubsystem<UNGGravityWorldSubsystem>())
		{
			GravitySubsystem->UnregisterSource(this);
		}
	}
	Super::OnUnregister();
}

void UNGRadialGravityComponent::Configure(const FVector& InRadii, float InRelief, float InSurfaceGravityScale, double InGravityFalloffDistance)
{
	Radii = InRadii.GetAbs().ComponentMax(FVector(1.0));
	Relief = FMath::Clamp(InRelief, 0.0f, 0.2f);
	SurfaceGravityScale = InSurfaceGravityScale;
	GravityFalloffDistance = FMath::Max(100.0, InGravityFalloffDistance);
}

bool UNGRadialGravityComponent::SampleGravity(const FVector& Position, FVector& OutDirection, float& OutScale) const
{
	const FVector ToCenter = GetComponentLocation() - Position;
	const double Distance = ToCenter.Size();
	if (Distance <= UE_SMALL_NUMBER)
	{
		return false;
	}

	const FVector LocalUp = GetComponentQuat().UnrotateVector(-ToCenter / Distance);
	const FVector Axes = (Radii * GetComponentScale()).GetAbs().ComponentMax(FVector(1.0));
	const double Radius = 1.0 / (LocalUp / Axes).Size();
	const double FieldStart = Radius * (1.0 + Relief);
	const double FieldEnd = FieldStart + GravityFalloffDistance;
	if (Distance >= FieldEnd)
	{
		return false;
	}

	OutDirection = ToCenter / Distance;
	OutScale = SurfaceGravityScale * (1.0 - FMath::SmoothStep(FieldStart, FieldEnd, Distance));
	return true;
}
