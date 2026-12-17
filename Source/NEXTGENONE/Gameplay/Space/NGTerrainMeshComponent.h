#pragma once

#include "ProceduralMeshComponent.h"
#include "NGTerrainMeshComponent.generated.h"

UCLASS()
class UNGTerrainMeshComponent final : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	explicit UNGTerrainMeshComponent(const FObjectInitializer& ObjectInitializer);
	virtual void GetMeshId(FString& OutMeshId) override;
};
