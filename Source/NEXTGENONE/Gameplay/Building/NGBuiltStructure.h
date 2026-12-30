#pragma once

#include "GameFramework/Actor.h"
#include "NGBuiltStructure.generated.h"

class APlayerState;
class UNGBuildDefinition;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class NEXTGENONE_API ANGBuiltStructure : public AActor
{
	GENERATED_BODY()

public:
	ANGBuiltStructure();
	void Initialize(const UNGBuildDefinition& InDefinition, APlayerState& Builder);
	const UNGBuildDefinition* GetDefinition() const { return Definition; }
	bool WasBuiltBy(const APlayerState* Builder) const;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void RebuildMeshes();

	UPROPERTY(ReplicatedUsing=RebuildMeshes)
	TObjectPtr<const UNGBuildDefinition> Definition;

	TWeakObjectPtr<APlayerState> BuilderState;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Meshes;
};
