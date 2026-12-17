#pragma once

#include "Gameplay/Space/NGSolarSystemDefinition.h"
#include "MeshSelectors/PCGMeshSelectorBase.h"
#include "PCGSettings.h"
#include "NGPCGAsteroidPointsSettings.generated.h"

class UPCGMeshSelectorWeighted;

UCLASS(Hidden)
class UNGPCGAsteroidSelector : public UPCGMeshSelectorBase
{
	GENERATED_BODY()

public:
	UPROPERTY(Instanced) TObjectPtr<UPCGMeshSelectorWeighted> WeightedSelector;

	virtual bool SelectMeshInstances(FPCGStaticMeshSpawnerContext& Context, const UPCGStaticMeshSpawnerSettings* Settings,
		const UPCGBasePointData* InPointData, TArray<FPCGMeshInstanceList>& OutMeshInstances, UPCGBasePointData* OutPointData) const override;
};

UCLASS(Hidden)
class UNGPCGAsteroidPointsSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	UPROPERTY() FTransform BeltTransform = FTransform::Identity;
	UPROPERTY() FNGAsteroidBelt Belt;
	UPROPERTY() int32 LayoutSeed = 0;
	UPROPERTY() TArray<FVector4> AvoidSpheres;

	virtual bool UseSeed() const override { return true; }
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override { return TEXT("NGAsteroidPoints"); }
	virtual FText GetDefaultNodeTitle() const override { return NSLOCTEXT("NGSpace", "AsteroidPoints", "Asteroid Belt Points"); }
	virtual EPCGSettingsType GetType() const override { return EPCGSettingsType::Spatial; }
#endif

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override { return {}; }
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override { return DefaultPointOutputPinProperties(); }
	virtual FPCGElementPtr CreateElement() const override;
};
