#pragma once

#include "Gameplay/Character/NextgenoneCharacter.h"
#include "NGBotCharacter.generated.h"

class UNGAIBehavior;

UCLASS(PrioritizeCategories = ("Team", "AI", "AI|Squad", "Gameplay"))
class NEXTGENONE_API ANGBotCharacter : public ANextgenoneCharacter
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;

	FName GetInitialTeamName() const { return InitialTeamName; }
	void SetInitialTeamName(FName NewTeamName) { InitialTeamName = NewTeamName; }
	void SetEscortLeader(APawn* NewLeader) { EscortLeader = NewLeader; }
	APawn* ResolveEscortLeader() const;
	bool ShouldEscortLeader() const { return bEscortTeamLeader; }
	float GetEscortDistance() const { return EscortDistance; }
	float GetEscortAngleDegrees() const { return EscortAngleDegrees; }
	float GetEscortLeashDistance() const { return EscortLeashDistance; }
	float GetPatrolRadius() const { return PatrolRadius; }
	FVector GetPatrolAnchor() const { return bHasPatrolAnchor ? PatrolAnchor : GetActorLocation(); }
	void SetPatrolAnchor(const FVector& NewAnchor) { PatrolAnchor = NewAnchor; bHasPatrolAnchor = true; }

	UPROPERTY(EditAnywhere, Category="AI", meta=(DisplayName="AI Behavior Class", DisplayPriority="1"))
	TSubclassOf<UNGAIBehavior> AIBehaviorClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Squad", meta=(DisplayPriority="1"))
	bool bEscortTeamLeader = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Squad", meta=(DisplayPriority="2", ClampMin="150.0", Units="cm"))
	float EscortDistance = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Squad", meta=(DisplayPriority="3", ClampMin="-180.0", ClampMax="180.0", Units="deg"))
	float EscortAngleDegrees = 135.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Squad", meta=(DisplayPriority="4", ClampMin="400.0", Units="cm"))
	float EscortLeashDistance = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Squad", meta=(DisplayPriority="5", ClampMin="0.0", Units="cm"))
	float PatrolRadius = 0.f;

private:
	UPROPERTY(EditAnywhere, Category = "Team", meta = (DisplayPriority = "1"))
	FName InitialTeamName = TEXT("Bots");

	TWeakObjectPtr<APawn> EscortLeader;
	FVector PatrolAnchor = FVector::ZeroVector;
	bool bHasPatrolAnchor = false;
};
