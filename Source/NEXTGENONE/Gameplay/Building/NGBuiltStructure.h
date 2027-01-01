#pragma once

#include "GameFramework/Actor.h"
#include "NGBuiltStructure.generated.h"

class APlayerState;
class UNGBuildDefinition;
class UStaticMeshComponent;

USTRUCT()
struct FNGCollapsedBlock
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<const UNGBuildDefinition> Definition;
	FVector Location = FVector::ZeroVector;
};

UCLASS(NotBlueprintable)
class NEXTGENONE_API ANGBuiltStructure : public AActor
{
	GENERATED_BODY()

public:
	ANGBuiltStructure();
	void Initialize(const UNGBuildDefinition& InDefinition, APlayerState& Builder);
	const UNGBuildDefinition* GetDefinition() const { return Definition; }
	float GetHealth() const { return Health; }
	float GetMaxHealth() const;
	float GetHealthPercent() const;
	static float PredictSupport(const UNGBuildDefinition& Block, const FTransform& Transform, const ANGBuiltStructure* Parent);
	void AttachSupports(ANGBuiltStructure* Parent);
	bool Dismantle(APlayerState* Builder, TArray<FNGCollapsedBlock>* OutCollapsed = nullptr);
	bool WasBuiltBy(const APlayerState* Builder) const;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION() void RebuildMeshes();
	bool CollapseAndDestroy(APlayerState* RestrictBuilder, TArray<FNGCollapsedBlock>* OutCollapsed, bool bSpawnSalvageDrops);
	static void SpawnSalvageDrop(UWorld& World, const UNGBuildDefinition& Block, const FVector& Location, float Ratio);

	UPROPERTY(ReplicatedUsing=RebuildMeshes)
	TObjectPtr<const UNGBuildDefinition> Definition;

	UPROPERTY(Replicated)
	float Stability = 0.f;

	UPROPERTY(Replicated)
	float Health = 100.f;

	bool bGrounded = false;
	TArray<TWeakObjectPtr<ANGBuiltStructure>> Links;
	TWeakObjectPtr<APlayerState> BuilderState;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Meshes;
};
