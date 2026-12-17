#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NGGravityWorldSubsystem.generated.h"

class UNGGravitySourceComponent;

UCLASS()
class NEXTGENONE_API UNGGravityWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterSource(UNGGravitySourceComponent* Source);
	void UnregisterSource(UNGGravitySourceComponent* Source);
	bool SampleGravity(const FVector& Position, FVector& OutDirection, float& OutScale) const;

private:
	TArray<TWeakObjectPtr<UNGGravitySourceComponent>> Sources;
};
