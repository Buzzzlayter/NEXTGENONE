#pragma once

#include "Components/ActorComponent.h"
#include "NGBuildComponent.generated.h"

class ANGBuiltStructure;
class UAnimMontage;
class UNGBuildDefinition;
class UNGInventoryManagerComponent;
class UInputMappingContext;
class UMaterialInterface;
class UPlayerInputSubsystem;
class USceneComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class ENGBuildAction : uint8
{
	Toggle, Close, Place, Rotate, NextBlueprint, Demolish, Undo
};

USTRUCT()
struct FNGBuildState
{
	GENERATED_BODY()

	UPROPERTY() bool bActive = false;
	UPROPERTY() uint8 QuarterTurns = 0;
	UPROPERTY() TObjectPtr<const UNGBuildDefinition> Blueprint;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FNGBuildStateChanged);

UCLASS(ClassGroup=Gameplay, PrioritizeCategories=("Building"))
class NEXTGENONE_API UNGBuildComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UNGBuildComponent();
	void BindInventory(UNGInventoryManagerComponent* NewInventory);
	bool CanExecute(ENGBuildAction Action) const;
	bool Execute(ENGBuildAction Action);
	UFUNCTION(BlueprintPure, Category=Building) bool IsBuilding() const { return State.bActive; }
	UFUNCTION(BlueprintPure, Category=Building) const UNGBuildDefinition* GetSelectedBlueprint() const { return State.Blueprint; }
	UFUNCTION(BlueprintPure, Category=Building) TArray<UNGBuildDefinition*> GetAvailableBlueprints() const;
	UFUNCTION(BlueprintPure, Category=Building) bool HasValidPlacement() const { return bValidPlacement; }
	UFUNCTION(BlueprintCallable, Category=Building) void ChooseBlueprint(const UNGBuildDefinition* Blueprint);
	UPROPERTY(BlueprintAssignable, Category=Building) FNGBuildStateChanged OnBuildStateChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	bool CanKeepMode() const;
	bool HasBuildingTool() const;
	bool Place();
	bool Demolish();
	bool Undo();
	void ResetMode();
	void PublishState();
	void RefreshMappingContext();
	void ClearPreview();
	void UpdatePreview();
	UFUNCTION() void InventoryChanged();
	UFUNCTION() void OnRep_State();
	UFUNCTION(Server, Reliable) void ServerChooseBlueprint(const UNGBuildDefinition* Blueprint);
	UFUNCTION(NetMulticast, Unreliable) void MulticastPlayPlacement();

	UPROPERTY(EditDefaultsOnly, Category=Building) TObjectPtr<UMaterialInterface> ValidPreviewMaterial;
	UPROPERTY(EditDefaultsOnly, Category=Building) TObjectPtr<UMaterialInterface> InvalidPreviewMaterial;
	UPROPERTY(EditDefaultsOnly, Category=Building) TObjectPtr<UAnimMontage> PlacementMontage;
	UPROPERTY(EditDefaultsOnly, Category=Building) TObjectPtr<UInputMappingContext> BuildMappingContext;
	UPROPERTY(ReplicatedUsing=OnRep_State) FNGBuildState State;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PreviewMeshes;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> PreviewRoot;
	TWeakObjectPtr<const UNGBuildDefinition> PreviewDefinition;
	TWeakObjectPtr<UNGInventoryManagerComponent> Inventory;
	TWeakObjectPtr<UPlayerInputSubsystem> InputSubsystem;
	FGuid MappingHandle;
	TArray<TWeakObjectPtr<ANGBuiltStructure>> Placements;
	double NextServerAction = 0.;
	bool bValidPlacement = false;
};
