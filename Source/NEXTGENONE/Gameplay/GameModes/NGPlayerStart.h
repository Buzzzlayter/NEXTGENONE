#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerStart.h"
#include "NGPlayerStart.generated.h"

UENUM(BlueprintType)
enum class ENGSpawnPlacementMode : uint8
{
	GravitySurface,
	ExactTransform,
	FreeSpace
};

USTRUCT(BlueprintType)
struct NEXTGENONE_API FNGSpawnPlacement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement")
	ENGSpawnPlacementMode Mode = ENGSpawnPlacementMode::GravitySurface;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement", meta=(ClampMin="0", Units="cm", EditCondition="Mode == ENGSpawnPlacementMode::GravitySurface"))
	float MaxDrop = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Placement", meta=(ClampMin="0", ClampMax="8", EditCondition="Mode == ENGSpawnPlacementMode::GravitySurface"))
	int32 SearchRings = 2;
};

UCLASS()
class NEXTGENONE_API ANGPlayerStart : public APlayerStart
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Placement")
	FNGSpawnPlacement Placement;
};
