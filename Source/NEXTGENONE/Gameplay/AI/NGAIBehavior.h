#pragma once

#include "HFSMState.h"
#include "NGAIBehavior.generated.h"

class ANGAIController;

/** Behavior state hosted by the shared Controller Blueprint FSM. */
UCLASS(Abstract, Blueprintable, BlueprintType)
class NEXTGENONE_API UNGAIBehavior : public UHFSMState
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintPure, Category="AI|Behavior")
	ANGAIController* GetController() const;

	virtual UWorld* GetWorld() const override;
	virtual bool UsesNativeGraph() const { return false; }
	virtual void StartNativeBehavior(ANGAIController* InController) {}
	virtual void StopNativeBehavior() {}
	virtual void TickNativeBehavior(float DeltaTime) {}
	virtual FString ExportGraphMermaid() const { return FString(); }
	virtual FString GetGraphDebugSummary() const { return FString(); }

protected:
	void SetControllerContext(ANGAIController* InController);

	/** GCFSM assigns this before Enter; the editor uses its type to validate nested task contexts. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="AI|Context")
	TObjectPtr<ANGAIController> Context;
};
