#pragma once

#include "Engine/DataAsset.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "NGBuildDefinition.generated.h"

class UStaticMesh;

USTRUCT(BlueprintType)
struct FNGBuildPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	FTransform Transform;
};

UCLASS(BlueprintType)
class NEXTGENONE_API UNGBuildDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	FText Category;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	TArray<FNGBuildPart> Parts;

	bool IsUsable() const;
	FBox GetBounds() const;
};

UCLASS(DisplayName="Construction Access")
class NEXTGENONE_API UNGInventoryFragment_Construction : public UNGInventoryItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category="Building")
	bool bEnablesBuilding = false;

	UPROPERTY(EditDefaultsOnly, Category="Building")
	TArray<TObjectPtr<UNGBuildDefinition>> Blueprints;
};
