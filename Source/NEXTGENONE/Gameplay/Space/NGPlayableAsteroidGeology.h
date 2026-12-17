#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "NGPlayableAsteroidGeology.generated.h"

class UStaticMesh;

UCLASS()
class NEXTGENONE_API UNGPlayableAsteroidGeology : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Geology")
	TArray<TObjectPtr<UStaticMesh>> CliffMeshes;

	UPROPERTY(EditAnywhere, Category="Geology")
	TArray<TObjectPtr<UStaticMesh>> RockMeshes;

	UPROPERTY(EditAnywhere, Category="Geology")
	TArray<TObjectPtr<UStaticMesh>> MineralMeshes;
};
