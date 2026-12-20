#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NGSpawnWorldSubsystem.generated.h"

class ACharacter;
struct FNGSpawnPlacement;

UCLASS()
class NEXTGENONE_API UNGSpawnWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// Returns false when no suitable surface exists. Callers decide whether to fall back or defer spawning.
	bool FindSpawnTransform(const FTransform& Start, const ACharacter& Template,
		const FNGSpawnPlacement& Placement, FTransform& Result) const;
};
