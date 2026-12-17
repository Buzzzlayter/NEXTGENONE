#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "NGGravitySourceComponent.generated.h"

UCLASS(Abstract, ClassGroup=(Gravity))
class NEXTGENONE_API UNGGravitySourceComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	virtual bool SampleGravity(const FVector& Position, FVector& OutDirection, float& OutScale) const
		PURE_VIRTUAL(UNGGravitySourceComponent::SampleGravity, return false;);

	UPROPERTY(EditAnywhere, Category="Gravity")
	int32 Priority = 0;

	bool bZeroGravityOutside = false;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
};

UCLASS(ClassGroup=(Gravity))
class NEXTGENONE_API UNGRadialGravityComponent : public UNGGravitySourceComponent
{
	GENERATED_BODY()

public:
	void Configure(const FVector& InRadii, float InRelief, float InSurfaceGravityScale, double InGravityFalloffDistance);
	virtual bool SampleGravity(const FVector& Position, FVector& OutDirection, float& OutScale) const override;

private:
	FVector Radii = FVector(1.0);
	float Relief = 0.0f;
	float SurfaceGravityScale = 0.0f;
	double GravityFalloffDistance = 100.0;
};
