#pragma once

#include "Components/ActorComponent.h"
#include "Gameplay/Building/NGBuildSnapAnchor.h"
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

USTRUCT()
struct FNGBuildCommand
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<const UNGBuildDefinition> Blueprint;
	UPROPERTY() TObjectPtr<ANGBuiltStructure> Anchor;
	UPROPERTY() FVector Origin = FVector::ZeroVector;
	UPROPERTY() FVector Direction = FVector::ForwardVector;
	UPROPERTY() FVector ExpectedLocation = FVector::ZeroVector;
	UPROPERTY() FQuat ExpectedRotation = FQuat::Identity;
	UPROPERTY() int32 Candidate = 0;
	UPROPERTY() uint8 RotationTicks = 0;
	UPROPERTY() uint8 Depth = 0;
	UPROPERTY() bool bRepeat = false;
	UPROPERTY() bool bDemolish = false;
	UPROPERTY() uint32 Sequence = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FNGBuildStateChanged);

UCLASS(ClassGroup=Gameplay, PrioritizeCategories=("Building"))
class NEXTGENONE_API UNGBuildComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UNGBuildComponent();
	void BindInventory(UNGInventoryManagerComponent* NewInventory);
	void RotateBlock(int32 Direction);
	void CycleRotationStep();
	int32 GetRotationStep() const { return RotationStep; }
	void ShiftBlock(int32 Direction);
	int32 GetDepthSteps() const { return DepthSteps; }
	void CycleCandidate(int32 Direction);
	void ToggleSnapping();
	int32 GetCandidateIndex() const { return CandidateIndex; }
	int32 GetRotationDegrees() const { return ((State.QuarterTurns * 6 + RotationOffset) % 24) * 15; }
	float GetStability() const { return Stability; }
	int32 GetCandidateCount() const { return CandidateCount; }
	bool IsSnappingEnabled() const;
	void RequestPlace(bool bRepeat = false);
	void RequestDemolish();
	void EndPlacement();
	bool CanExecute(ENGBuildAction Action) const;
	bool Execute(ENGBuildAction Action);
	UFUNCTION(BlueprintPure, Category=Building) bool IsBuilding() const { return State.bActive; }
	UFUNCTION(BlueprintPure, Category=Building) bool IsDemolishMode() const { return State.bActive && bDemolishMode; }
	UFUNCTION(BlueprintCallable, Category=Building) void SetDemolishMode(bool bEnabled);
	UFUNCTION(BlueprintCallable, Category=Building) void ToggleDemolishMode();
	UFUNCTION(BlueprintPure, Category=Building) ANGBuiltStructure* GetDemolishTarget() const { return DemolishTarget.Get(); }
	UFUNCTION(BlueprintPure, Category=Building) const UNGBuildDefinition* GetSelectedBlueprint() const { return PendingBlueprint.IsValid() ? PendingBlueprint.Get() : State.Blueprint.Get(); }
	UFUNCTION(BlueprintPure, Category=Building) TArray<UNGBuildDefinition*> GetAvailableBlueprints() const;
	UFUNCTION(BlueprintPure, Category=Building) bool HasValidPlacement() const { return bValidPlacement; }
	UFUNCTION(BlueprintPure, Category=Building) bool CanAffordBlueprint(const UNGBuildDefinition* Blueprint) const;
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
	bool ConsumeBlueprintCost(const UNGBuildDefinition& Blueprint);
	void RefundBlueprintCost(const UNGBuildDefinition& Blueprint, float Ratio, const FVector& DropOrigin);
	bool Place();
	bool CaptureView(FNGBuildCommand& Command) const;
	const UNGBuildDefinition* ResolvePreferredBlueprint(const TArray<UNGBuildDefinition*>& Available) const;
	void ResetBrush();
	UFUNCTION(Server, Reliable) void ServerSubmit(const FNGBuildCommand& Command);
	UFUNCTION(Client, Reliable) void ClientPlacementResult(uint32 Sequence, ANGBuiltStructure* Structure);
	bool Demolish();
	bool Undo();
	void ResetMode();
	void PublishState();
	void RefreshMappingContext();
	void ClearPreview();
	void ClearDemolishTarget();
	void UpdatePreview(float DeltaTime = 0.f);
	void UpdateDemolishPreview();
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
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PreviewLegMeshes;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> PreviewRoot;
	TWeakObjectPtr<ANGBuiltStructure> DemolishTarget;
	bool bDemolishMode = false;
	TWeakObjectPtr<const UNGBuildDefinition> PreviewDefinition;
	TWeakObjectPtr<const UNGBuildDefinition> PendingBlueprint;
	TWeakObjectPtr<const UNGBuildDefinition> LastSelectedBlueprint;
	TWeakObjectPtr<UNGInventoryManagerComponent> Inventory;
	TWeakObjectPtr<UPlayerInputSubsystem> InputSubsystem;
	FGuid MappingHandle;
	TArray<TWeakObjectPtr<ANGBuiltStructure>> Placements;
	const FNGBuildCommand* ExecutingCommand = nullptr;
	FNGBuildCommand PreviewCommand;
	TWeakObjectPtr<ANGBuiltStructure> FastAnchor;
	TWeakObjectPtr<ANGBuiltStructure> CandidateTarget;
	FTransform SmoothedPreviewTransform = FTransform::Identity;
	FNGBuildSnapAnchor SnapAnchor;
	float Stability = 0.f;
	int32 RotationStep = 15;
	int32 RotationOffset = 0;
	int32 DepthSteps = 0;
	int32 CandidateIndex = 0;
	int32 CandidateCount = 0;
	uint32 PlacementSequence = 0;
	bool bSnap = true;
	bool bHolding = false;
	bool bPendingPlacement = false;
	bool bHasSmoothedPreview = false;
	bool bHasLastSnap = false;
	double NextServerAction = 0.;
	bool bValidPlacement = false;
};
