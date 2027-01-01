#pragma once

#include "Gameplay/AI/States/NGAIActionState.h"
#include "AITypes.h"
#include "NGAIMoveState.generated.h"

class UPathFollowingComponent;
class UNGPlanetNavComponent;

UENUM(BlueprintType)
enum class ENGAIMoveDestination : uint8
{
	Point,
	LastKnownTarget,
	Reposition,
	FollowLeader
};

UCLASS(Blueprintable)
class NEXTGENONE_API UNGAIMoveState : public UNGAIActionState
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Move", meta=(ExposeOnSpawn="true")) ENGAIMoveDestination DestinationType = ENGAIMoveDestination::Point;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Move", meta=(ExposeOnSpawn="true", EditCondition="DestinationType == ENGAIMoveDestination::Point")) FVector Destination = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Move", meta=(ExposeOnSpawn="true", EditCondition="DestinationType == ENGAIMoveDestination::Point")) bool bRelativeToPawn = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Move", meta=(ExposeOnSpawn="true", ClampMin="0")) float AcceptanceRadius = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Move", meta=(ExposeOnSpawn="true", ClampMin="100", EditCondition="DestinationType == ENGAIMoveDestination::Reposition")) float MinTargetDistance = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Move", meta=(ExposeOnSpawn="true", ClampMin="100", EditCondition="DestinationType == ENGAIMoveDestination::Reposition")) float MaxTargetDistance = 1200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Move", meta=(ExposeOnSpawn="true", ClampMin="0", EditCondition="DestinationType == ENGAIMoveDestination::Reposition")) float MinMoveDistance = 200.f;
protected:
	virtual void StartAction() override;
	virtual void Tick(float DeltaTime) override;
	virtual void ReleaseActionResources() override;
private:
	bool ResolveDestination(FVector& Goal, bool& bOutFollowingLeader) const;
	bool ResolveEscortSlot(const class ANGBotCharacter& Bot, const APawn& Leader, FVector& OutGoal) const;
	bool ResolvePatrolPoint(const class ANGBotCharacter& Bot, FVector& OutGoal) const;
	TWeakObjectPtr<UPathFollowingComponent> PathFollowing;
	FAIRequestID MoveRequestID = FAIRequestID::InvalidRequest;
	FDelegateHandle MoveFinishedHandle;
	TWeakObjectPtr<const UNGPlanetNavComponent> ActivePlanetNav;
	TWeakObjectPtr<APawn> ActiveFollowLeader;
	TArray<FVector> PlanetWaypoints;
	FVector PlanetGoal = FVector::ZeroVector;
	FVector LastProgressLocation = FVector::ZeroVector;
	int32 CurrentWaypointIndex = 0;
	float StuckTimer = 0.f;
	float FollowRepathTimer = 0.f;
	bool bUsingPlanetNav = false;
	bool bRepathedOnce = false;
	bool bFollowingLeader = false;
};
