#pragma once

#include "Gameplay/AI/NGAIBehavior.h"
#include "Gameplay/AI/NGAIEvents.h"
#include "Gameplay/AI/States/NGAIActionState.h"
#include "Templates/Function.h"
#include "TimerManager.h"
#include "NGAIGraphBehavior.generated.h"

class UNGAIGraphBehavior;

/** Runtime context passed to lightweight C++ graph state callbacks. */
struct NEXTGENONE_API FNGAIGraphLaneContext
{
	UNGAIGraphBehavior* Behavior = nullptr;
	ANGAIController* Controller = nullptr;
	FName LaneName;
	FName StateName;
	uint64 StateRunSerial = 0;

	void PostEvent(FName EventName) const;
	void PostEventToLane(FName TargetLane, FName EventName) const;
	float GetTimeInState() const;
	bool IsStillActive() const;
};

struct NEXTGENONE_API FNGAIGraphNodeDef
{
	FName Name;
	TSubclassOf<UNGAIActionState> ActionClass;
	TFunction<void(UNGAIActionState&, ANGAIController&)> ConfigureAction;
	TFunction<void(FNGAIGraphLaneContext&)> OnEnter;
	TFunction<void(FNGAIGraphLaneContext&, float)> OnTick;
	TFunction<void(FNGAIGraphLaneContext&, FName)> OnExit;
	float WaitDuration = -1.f;
	FName WaitEvent = NGAIEvents::Succeeded;
	int32 ActionInstanceIndex = INDEX_NONE;
};

struct NEXTGENONE_API FNGAIGraphTransitionDef
{
	FName FromState;
	FName Event;
	FName ToState;
	TFunction<bool(const ANGAIController&)> Guard;
	bool bAllowSelfTransition = false;
};

struct NEXTGENONE_API FNGAIGraphLane
{
	FName Name;
	FName InitialState;
	TArray<FName> NodeOrder;
	TMap<FName, FNGAIGraphNodeDef> Nodes;
	TArray<FNGAIGraphTransitionDef> Transitions;

	FName ActiveState;
	FName LastEvent;
	double StateEnterTime = 0.;
	uint64 StateRunSerial = 0;
	TArray<FName> PendingEvents;
	FTimerHandle WaitTimerHandle;
	bool bRunning = false;
};

/** Declarative builder for a single lane inside UNGAIGraphBehavior::BuildGraph(). */
class NEXTGENONE_API FNGAIGraphLaneBuilder
{
public:
	explicit FNGAIGraphLaneBuilder(FNGAIGraphLane& InLane) : Lane(InLane) {}

	FNGAIGraphLaneBuilder& SetInitialState(FName StateName);

	FNGAIGraphLaneBuilder& AddState(
		FName StateName,
		TFunction<void(FNGAIGraphLaneContext&)> OnEnter = nullptr,
		TFunction<void(FNGAIGraphLaneContext&, float)> OnTick = nullptr,
		TFunction<void(FNGAIGraphLaneContext&, FName)> OnExit = nullptr);

	FNGAIGraphLaneBuilder& AddWaitState(
		FName StateName,
		float DurationSeconds,
		FName CompletedEvent = NGAIEvents::Succeeded);

	template <typename ActionT>
	FNGAIGraphLaneBuilder& AddActionState(
		FName StateName,
		TFunction<void(ActionT&, ANGAIController&)> Configure = nullptr)
	{
		static_assert(TIsDerivedFrom<ActionT, UNGAIActionState>::Value, "ActionT must derive from UNGAIActionState");
		FNGAIGraphNodeDef Node;
		Node.Name = StateName;
		Node.ActionClass = ActionT::StaticClass();
		if (Configure)
		{
			Node.ConfigureAction = [TypedConfigure = MoveTemp(Configure)](UNGAIActionState& BaseAction, ANGAIController& Controller)
			{
				TypedConfigure(*CastChecked<ActionT>(&BaseAction), Controller);
			};
		}
		AddNodeInternal(MoveTemp(Node));
		return *this;
	}

	FNGAIGraphLaneBuilder& AddTransition(
		FName FromState,
		FName Event,
		FName ToState,
		TFunction<bool(const ANGAIController&)> Guard = nullptr,
		bool bAllowSelfTransition = false);

	FNGAIGraphLaneBuilder& AddAnyTransition(
		FName Event,
		FName ToState,
		TFunction<bool(const ANGAIController&)> Guard = nullptr,
		bool bAllowSelfTransition = false);

private:
	void AddNodeInternal(FNGAIGraphNodeDef&& Node);
	FNGAIGraphLane& Lane;
};

/**
 * Native C++ asynchronous state-graph virtual machine for AI behaviors.
 * Supports parallel lanes, declarative transitions, async next-tick event pumping,
 * reuse of UNGAIActionState nodes, Mermaid diagram export, and 3D debug draw.
 */
UCLASS(Abstract, BlueprintType)
class NEXTGENONE_API UNGAIGraphBehavior : public UNGAIBehavior
{
	GENERATED_BODY()

public:
	virtual bool UsesNativeGraph() const override { return true; }
	virtual void StartNativeBehavior(ANGAIController* InController) override;
	virtual void StopNativeBehavior() override;
	virtual void TickNativeBehavior(float DeltaTime) override;
	virtual FString ExportGraphMermaid() const override;
	virtual FString GetGraphDebugSummary() const override;

	bool IsGraphRunning() const { return bGraphRunning; }
	FName GetActiveState(FName LaneName) const;
	float GetTimeInState(FName LaneName) const;
	bool IsLaneStateActive(FName LaneName, FName StateName, uint64 ExpectedSerial) const;

	void PostEvent(FName LaneName, FName EventName);
	void PostEventAll(FName EventName);
	void FlushPendingEvents();

protected:
	/** Subclasses declare lanes, states, and transitions here. Called once lazily. */
	virtual void BuildGraph() PURE_VIRTUAL(UNGAIGraphBehavior::BuildGraph, );
	virtual void OnGraphStarted() {}
	virtual void OnGraphStopped() {}
	virtual void OnGraphTick(float DeltaTime) {}

	FNGAIGraphLaneBuilder AddLane(FName LaneName);

private:
	void EnsureGraphBuilt();
	void ScheduleEventPump();
	void EnterLaneState(FNGAIGraphLane& Lane, FName StateName);
	void ExitLaneState(FNGAIGraphLane& Lane, FName ExitEvent);
	void ProcessLaneEvent(FNGAIGraphLane& Lane, FName EventName);
	UNGAIActionState* ResolveActionInstance(FNGAIGraphLane& Lane, FNGAIGraphNodeDef& Node);
	FNGAIGraphLane* FindLane(FName LaneName);
	const FNGAIGraphLane* FindLane(FName LaneName) const;
	double GetCurrentTime() const;
	void DrawDebugOverlay() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNGAIActionState>> ManagedActionStates;

	TArray<FNGAIGraphLane> Lanes;
	FTimerHandle EventPumpTimer;
	uint64 RunSerial = 0;
	bool bGraphBuilt = false;
	bool bGraphRunning = false;
	bool bPumpScheduled = false;
};
