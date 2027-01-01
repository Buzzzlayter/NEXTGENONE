#pragma once

#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "Inventory/NGInventoryItemDefinition.h"
#include "NGBuildDefinition.generated.h"

class UTexture2D;

UENUM(BlueprintType)
enum class ENGBuildCamera : uint8
{
	KeepCurrent,
	RightShoulder,
	LeftShoulder,
	FirstPerson
};

USTRUCT(BlueprintType)
struct FNGBuildCostEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	TSubclassOf<UNGInventoryItemDefinition> ItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building", meta=(ClampMin="1"))
	int32 Count = 1;
};

USTRUCT(BlueprintType)
struct FNGBuildPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	TSoftObjectPtr<UStaticMesh> StreamedMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Building")
	FTransform Transform;

	FORCEINLINE UStaticMesh* ResolveMesh() const
	{
		return Mesh ? Mesh.Get() : StreamedMesh.LoadSynchronous();
	}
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
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	ENGBuildCamera CameraPreset = ENGBuildCamera::KeepCurrent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	TArray<FNGBuildPart> Parts;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Cost")
	TArray<FNGBuildCostEntry> BuildCost;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Cost", meta=(ClampMin="0", ClampMax="1"))
	float RefundRatio = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building|Integrity", meta=(ClampMin="1"))
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category="Building|Integrity", meta=(ClampMin="0"))
	float BlockWeight = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Building|Integrity", meta=(ClampMin="0"))
	float BlockMaxHorizontalLoad = 6.f;

	UPROPERTY(EditDefaultsOnly, Category="Building|Integrity", meta=(ClampMin="0"))
	float BlockMaxVerticalLoad = 12.f;

	bool IsUsable() const;
	FBox GetBounds() const;
	FText FormatCostText() const;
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
