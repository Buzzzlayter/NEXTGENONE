#pragma once

#include "Gameplay/AI/Graph/NGAIGraphBehavior.h"
#include "Templates/SubclassOf.h"
#include "NGAlliedRobotBehavior.generated.h"

class UNGInventoryItemDefinition;
class UNGAIMemoryComponent;
class UNGAbilitySystemComponent;
struct FOnAttributeChangeData;

namespace NGAlliedRobotGraph
{
	inline const FName LaneLocomotion(TEXT("Locomotion"));
	inline const FName LaneCombat(TEXT("Combat"));

	inline const FName StateStandby(TEXT("Standby"));
	inline const FName StateEscortLeader(TEXT("EscortLeader"));
	inline const FName StateAdvanceToTarget(TEXT("AdvanceToTarget"));
	inline const FName StateReposition(TEXT("Reposition"));
	inline const FName StateTacticalStep(TEXT("TacticalStep"));
	inline const FName StateEquipJetpack(TEXT("EquipJetpack"));
	inline const FName StateJetpackLeap(TEXT("JetpackLeap"));
	inline const FName StateMoveToOrder(TEXT("MoveToOrder"));
	inline const FName StateHoldOrder(TEXT("HoldOrder"));
	inline const FName StateMoveCooldown(TEXT("MoveCooldown"));

	inline const FName StateCombatIdle(TEXT("CombatIdle"));
	inline const FName StateEquipWeapon(TEXT("EquipWeapon"));
	inline const FName StateFireBurst(TEXT("FireBurst"));
	inline const FName StateReload(TEXT("Reload"));
	inline const FName StateFireCooldown(TEXT("FireCooldown"));

	inline const FName EvLeaderMoved(TEXT("LeaderMoved"));
	inline const FName EvLeashExceeded(TEXT("LeashExceeded"));
	inline const FName EvNeedAdvance(TEXT("NeedAdvance"));
	inline const FName EvReposition(TEXT("Reposition"));
	inline const FName EvTacticalStep(TEXT("TacticalStep"));
	inline const FName EvJetpackEquip(TEXT("JetpackEquip"));
	inline const FName EvJetpackLeap(TEXT("JetpackLeap"));
	inline const FName EvOrderMove(TEXT("OrderMove"));
	inline const FName EvOrderAttack(TEXT("OrderAttack"));
	inline const FName EvOrderRecall(TEXT("OrderRecall"));
	inline const FName EvTargetLost(TEXT("TargetLost"));
	inline const FName EvNeedEquip(TEXT("NeedEquip"));
	inline const FName EvNeedReload(TEXT("NeedReload"));
	inline const FName EvEngageTarget(TEXT("EngageTarget"));
}

UENUM(BlueprintType)
enum class ENGAlliedRobotOrder : uint8
{
	FollowLeader,
	GuardLocation,
	AttackTarget
};

UENUM(BlueprintType)
enum class ENGAlliedRobotRole : uint8
{
	Auto,
	Vanguard,
	Flanker,
	Overwatch
};

/**
 * Native C++ Graph VM behavior for an allied robot:
 * - Locomotion lane: escorts the team leader (player), respects leash distance,
 *   and advances toward hostiles when out of weapon range while staying near the leader.
 * - Combat lane: automatically equips a weapon, reloads, and fires controlled bursts
 *   at visible hostile targets with clear line of sight.
 */
UCLASS(Blueprintable, BlueprintType, DisplayName="AI Behavior - Allied Robot (C++ Graph)")
class NEXTGENONE_API UNGAlliedRobotBehavior : public UNGAIGraphBehavior
{
	GENERATED_BODY()

public:
	/** Optional explicit weapon definition to equip. If null, selects the first weapon in inventory. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot")
	TSubclassOf<UNGInventoryItemDefinition> WeaponItemClass;

	/** Optional explicit jetpack definition to equip. If null, auto-detects any UNGJetpackDefinition in inventory. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot")
	TSubclassOf<UNGInventoryItemDefinition> JetpackItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="1.5", Units="s"))
	float JetpackCooldown = 5.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="300.0", Units="cm"))
	float EngageRange = 2200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="50.0", Units="cm"))
	float EscortHoldTolerance = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="0.1", Units="s"))
	float BurstDuration = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="0.05", Units="s"))
	float BurstCooldown = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="0.05", Units="s"))
	float MoveRetryCooldown = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot")
	ENGAlliedRobotRole TacticalRole = ENGAlliedRobotRole::Auto;

	/** Automatically fans out escort angles/distances when multiple friendly bots share a leader. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot")
	bool bAutoSpreadFormation = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="1.0", Units="s"))
	float RepositionCooldown = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|AlliedRobot", meta=(ClampMin="0.05", Units="s"))
	float BrainEvaluateInterval = 0.25f;

	/** Server-only: routes a player's Ping into a Guard, Attack, or Recall command for friendly allied robots. */
	static int32 DispatchPingOrder(const APawn& Commander, const FVector& WorldLocation, AActor* HitActor);

	void ReceivePingOrder(ENGAlliedRobotOrder NewOrder, const APawn* Commander, const FVector& WorldLocation, AActor* TargetActor);
	ENGAlliedRobotOrder GetActiveOrder() const { return ActiveOrder; }

	virtual FString GetGraphDebugSummary() const override;

protected:
	virtual void BuildGraph() override;
	virtual void OnGraphStarted() override;
	virtual void OnGraphStopped() override;

private:
	void AssignSquadRoleAndFormation();
	void EvaluateTactics();
	void OnVitalChanged(const FOnAttributeChangeData& Data);
	void ScheduleNextReposition(double Now, float Multiplier = 1.f);
	void ScheduleNextPerimeterShift(double Now);
	void GetRoleRangeBand(float& OutMinDist, float& OutMaxDist) const;
	bool ProjectNavPoint(const APawn& Pawn, const FVector& Candidate, FVector& OutProjected) const;
	bool IsPointClearOfAllies(const APawn& Pawn, const FVector& Point, float MinSeparation = 250.f) const;
	bool ComputeCurvedFlankPoint(const APawn& Pawn, const FVector& TargetLoc, float StepDist, FVector& OutPoint);
	bool ComputeJetpackDestination(const APawn& Pawn, const FVector& DesiredAnchor, bool bCombatFlank, FVector& OutLanding);
	bool ComputePerimeterWatchPoint(const APawn& Pawn, const FVector& Anchor, FVector& OutPoint);
	FVector ResolveOrderSlotLocation() const;
	const TCHAR* GetActiveRoleName() const;
	const TCHAR* GetActiveOrderName() const;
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
	ENGAlliedRobotRole ActiveRole = ENGAlliedRobotRole::Vanguard;
	ENGAlliedRobotOrder ActiveOrder = ENGAlliedRobotOrder::FollowLeader;
	FVector OrderLocation = FVector::ZeroVector;
	FVector PendingTacticalDestination = FVector::ZeroVector;
	FVector PendingJetpackDestination = FVector::ZeroVector;
	TWeakObjectPtr<AActor> OrderTarget;
	int32 SquadSlotIndex = 0;
	int32 FlankSideSign = 1;
	int32 ConsecutiveBurstsAtSpot = 0;
	double LastDamageTime = -10.;
	double NextRepositionTime = 0.;
	double NextBlockedRepositionTime = 0.;
	double NextJetpackTime = 0.;
	double NextPerimeterShiftTime = 0.;
	FString LastDiagnostic;
	bool bOwnsCombatFocus = false;
};
