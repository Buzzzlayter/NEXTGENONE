#pragma once

#include "Map/UIMarkerModel.h"
#include "NGPawnMarkerModel.generated.h"

UCLASS(Blueprintable, EditInlineNew, DefaultToInstanced)
class NEXTGENONE_API UNGPawnMarkerModel : public UUIMarkerModel
{
	GENERATED_BODY()

public:
	virtual FVector GetMovementDirection() const override { return MovementDirection; }
	virtual void UpdateFromTransform(const FTransform& Transform) override;

protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnRep_MovementDirection();

	UPROPERTY(ReplicatedUsing = OnRep_MovementDirection)
	FVector_NetQuantizeNormal MovementDirection = FVector::ZeroVector;
};
