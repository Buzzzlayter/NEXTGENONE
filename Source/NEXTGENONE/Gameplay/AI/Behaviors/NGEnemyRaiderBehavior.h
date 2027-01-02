#pragma once

#include "Gameplay/AI/Graph/NGAIGraphBehavior.h"
#include "Templates/SubclassOf.h"
#include "NGEnemyRaiderBehavior.generated.h"

class UNGInventoryItemDefinition;
class UNGAIMemoryComponent;
class UNGAbilitySystemComponent;
struct FOnAttributeChangeData;

namespace NGEnemyRaiderGraph
{
	inline const FName LaneLocomotion(TEXT("Locomotion"));
	inline const FName LaneCombat(TEXT("Combat"));

	inline const FName StatePatrol(TEXT("Patrol"));
	inline const FName StateRushTarget(TEXT("RushTarget"));
	inline const FName StateFlankStrafe(TEXT("FlankStrafe"));
	inline const FName StateDodgeDash(TEXT("DodgeDash"));
	inline const FName StateDodgeRoll(TEXT("DodgeRoll"));
	inline const FName StateEquipJetpack(TEXT("EquipJetpack"));
	inline const FName StateJetpackLeap(TEXT("JetpackLeap"));
	inline const FName StateMoveCooldown(TEXT("MoveCooldown"));

	inline const FName StateCombatIdle(TEXT("CombatIdle"));
	inline const FName StateEquipWeapon(TEXT("EquipWeapon"));
	inline const FName StateFireBurst(TEXT("FireBurst"));
	inline const FName StateReload(TEXT("Reload"));
	inline const FName StateFireCooldown(TEXT("FireCooldown"));

	inline const FName EvRush(TEXT("Rush"));
	inline const FName EvFlank(TEXT("Flank"));
	inline const FName EvDodgeDash(TEXT("DodgeDash"));
	inline const FName EvDodgeRoll(TEXT("DodgeRoll"));
	inline const FName EvJetpackEquip(TEXT("JetpackEquip"));
	inline const FName EvJetpackLeap(TEXT("JetpackLeap"));
	inline const FName EvTargetLost(TEXT("TargetLost"));
	inline const FName EvNeedEquip(TEXT("NeedEquip"));
	inline const FName EvNeedReload(TEXT("NeedReload"));
	inline const FName EvEngageTarget(TEXT("EngageTarget"));
}

/**
 * Agile enemy raider C++ Graph behavior:
 * - Sprints aggressively to flank and pressure targets
 * - Reactively dodges with Dash and Roll when taking damage or under close threat
 * - Launches forward jetpack boosts to close distance, flank, or evade
 * - Auto-equips weapon/jetpack, reloads, and fires aggressive bursts
 */
UCLASS(Blueprintable, BlueprintType, DisplayName="AI Behavior - Enemy Raider (C++ Graph)")
class NEXTGENONE_API UNGEnemyRaiderBehavior : public UNGAIGraphBehavior
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider")
	TSubclassOf<UNGInventoryItemDefinition> WeaponItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider")
	TSubclassOf<UNGInventoryItemDefinition> JetpackItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="300.0", Units="cm"))
	float EngageRange = 2600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="200.0", Units="cm"))
	float PreferredMinRange = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="400.0", Units="cm"))
	float PreferredMaxRange = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="0.5", Units="s"))
	float DodgeCooldown = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="1.5", Units="s"))
	float JetpackCooldown = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="0.1", Units="s"))
	float BurstDuration = 1.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="0.05", Units="s"))
	float BurstCooldown = 0.42f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider", meta=(ClampMin="0.05", Units="s"))
	float BrainEvaluateInterval = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|EnemyRaider")
	bool bSprintInCombat = true;

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category="AI|Editor")
	static bool CreateOrUpdateBehaviorBlueprint(const FString& AssetPath = TEXT("/Game/Gameplay/AI/Behaviors/BP_AIBehavior_EnemyRaider"));
#endif

	virtual FString GetGraphDebugSummary() const override;

protected:
	virtual void BuildGraph() override;
	virtual void OnGraphStarted() override;
	virtual void OnGraphStopped() override;

private:
	void EvaluateTactics();
	void OnVitalChanged(const FOnAttributeChangeData& Data);
	void ApplySprintGait(bool bSprint);
	void ApplyLateralDodgeInput();
	bool ProjectNavPoint(const APawn& Pawn, const FVector& Candidate, FVector& OutProjected) const;
	bool ComputeFlankPoint(const APawn& Pawn, const FVector& TargetLoc, FVector& OutPoint);
	bool ComputeJetpackDestination(const APawn& Pawn, const FVector& TargetLoc, bool bFlankLeap, FVector& OutLanding);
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
	FVector PendingFlankPoint = FVector::ZeroVector;
	FVector PendingJetpackDestination = FVector::ZeroVector;
	FString LastDiagnostic;
	double NextDodgeTime = 0.;
	double NextJetpackTime = 0.;
	double NextFlankTime = 0.;
	double LastDamageTime = -100.;
	float StrafeSign = 1.f;
	bool bWantsReactiveDodge = false;
	bool bAppliedSprint = false;
	bool bOwnsCombatFocus = false;
};
