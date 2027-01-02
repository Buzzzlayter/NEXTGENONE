#pragma once

#include "Gameplay/AI/Graph/NGAIGraphBehavior.h"
#include "Templates/SubclassOf.h"
#include "NGSkirmisherEnemyBehavior.generated.h"

class UNGInventoryItemDefinition;
class UNGAIMemoryComponent;
class UNGAbilitySystemComponent;
struct FOnAttributeChangeData;

namespace NGSkirmisherEnemyGraph
{
	inline const FName LaneLocomotion(TEXT("Locomotion"));
	inline const FName LaneCombat(TEXT("Combat"));

	inline const FName StateStandby(TEXT("Standby"));
	inline const FName StatePatrol(TEXT("Patrol"));
	inline const FName StateHuntTarget(TEXT("HuntTarget"));
	inline const FName StateSprintFlank(TEXT("SprintFlank"));
	inline const FName StateReposition(TEXT("Reposition"));
	inline const FName StateDodgeRoll(TEXT("DodgeRoll"));
	inline const FName StateEquipJetpack(TEXT("EquipJetpack"));
	inline const FName StateJetpackAssault(TEXT("JetpackAssault"));
	inline const FName StateMoveCooldown(TEXT("MoveCooldown"));

	inline const FName StateCombatIdle(TEXT("CombatIdle"));
	inline const FName StateEquipWeapon(TEXT("EquipWeapon"));
	inline const FName StateFireBurst(TEXT("FireBurst"));
	inline const FName StateReload(TEXT("Reload"));
	inline const FName StateFireCooldown(TEXT("FireCooldown"));

	inline const FName EvPatrol(TEXT("Patrol"));
	inline const FName EvHuntTarget(TEXT("HuntTarget"));
	inline const FName EvSprintFlank(TEXT("SprintFlank"));
	inline const FName EvReposition(TEXT("Reposition"));
	inline const FName EvDodgeRoll(TEXT("DodgeRoll"));
	inline const FName EvJetpackEquip(TEXT("JetpackEquip"));
	inline const FName EvJetpackLeap(TEXT("JetpackLeap"));
	inline const FName EvTargetLost(TEXT("TargetLost"));
	inline const FName EvNeedEquip(TEXT("NeedEquip"));
	inline const FName EvNeedReload(TEXT("NeedReload"));
	inline const FName EvEngageTarget(TEXT("EngageTarget"));
}

/**
 * Native C++ Graph VM behavior for an aggressive, mobile skirmisher enemy:
 * - Sprints along curved flanking arcs (ALS Sprinting gait) and hunts lost targets.
 * - Reactively dodge-rolls (TAG_NGInputRoll) out of incoming fire or damage.
 * - Uses forward-arc jetpack leaps (UNGAIJetpackMoveState) to flank, close distance, or evade.
 * - Auto-equips weapons/jetpacks from inventory, reloads, and fires aggressive bursts.
 */
UCLASS(Blueprintable, BlueprintType, DisplayName="AI Behavior - Skirmisher Enemy (C++ Graph)")
class NEXTGENONE_API UNGSkirmisherEnemyBehavior : public UNGAIGraphBehavior
{
	GENERATED_BODY()

public:
	/** Optional explicit weapon definition. If null, selects the first weapon in inventory. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher")
	TSubclassOf<UNGInventoryItemDefinition> WeaponItemClass;

	/** Optional explicit jetpack definition. If null, auto-detects any UNGJetpackDefinition in inventory. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher")
	TSubclassOf<UNGInventoryItemDefinition> JetpackItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="400.0", Units="cm"))
	float PreferredMinRange = 480.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="600.0", Units="cm"))
	float PreferredMaxRange = 1750.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="600.0", Units="cm"))
	float EngageRange = 2600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="0.2", Units="s"))
	float BurstDuration = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="0.1", Units="s"))
	float BurstCooldown = 0.42f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="0.8", Units="s"))
	float DodgeCooldown = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="1.5", Units="s"))
	float JetpackCooldown = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="1.0", Units="s"))
	float FlankCooldown = 2.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Skirmisher", meta=(ClampMin="0.05", Units="s"))
	float BrainEvaluateInterval = 0.2f;

	virtual FString GetGraphDebugSummary() const override;

protected:
	virtual void BuildGraph() override;
	virtual void OnGraphStarted() override;
	virtual void OnGraphStopped() override;

private:
	void EvaluateTactics();
	void OnVitalChanged(const FOnAttributeChangeData& Data);
	void SetSprintingDesired(bool bSprint) const;
	bool ProjectNavPoint(const APawn& Pawn, const FVector& Candidate, FVector& OutProjected) const;
	bool IsPointClearOfAllies(const APawn& Pawn, const FVector& Point, float MinSeparation = 240.f) const;
	bool ComputeCurvedFlankPoint(const APawn& Pawn, const FVector& TargetLoc, float StepDist, FVector& OutPoint);
	bool ComputeJetpackDestination(const APawn& Pawn, const FVector& TargetLoc, bool bEvade, FVector& OutLanding);
	bool ComputePatrolDestination(const APawn& Pawn, FVector& OutPoint);
	void ApplyLateralDodgeInput(const APawn& Pawn, const FVector& ThreatLoc);
	TSubclassOf<UNGInventoryItemDefinition> ResolveWeaponItemClass(const ANGAIController& Controller) const;
	TSubclassOf<UNGInventoryItemDefinition> ResolveJetpackItemClass(const ANGAIController& Controller) const;

	TWeakObjectPtr<UNGAIMemoryComponent> ObservedMemory;
	TWeakObjectPtr<UNGAbilitySystemComponent> ObservedASC;
	FDelegateHandle MemoryUpdatedHandle;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle ShieldChangedHandle;
	FTimerHandle BrainEvaluateTimer;
	FTimerHandle FireCooldownTimer;
	FRandomStream Rng;
	FVector PendingFlankDestination = FVector::ZeroVector;
	FVector PendingJetpackDestination = FVector::ZeroVector;
	FVector PendingPatrolDestination = FVector::ZeroVector;
	FVector LastDodgeThreatLocation = FVector::ZeroVector;
	int32 FlankSideSign = 1;
	int32 ConsecutiveBurstsAtSpot = 0;
	double LastDamageTime = -10.;
	double NextDodgeTime = 0.;
	double NextJetpackTime = 0.;
	double NextFlankTime = 0.;
	double NextPatrolTime = 0.;
	FString LastDiagnostic;
	bool bOwnsCombatFocus = false;
};
