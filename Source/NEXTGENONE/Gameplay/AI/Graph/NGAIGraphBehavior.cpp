#include "Gameplay/AI/Graph/NGAIGraphBehavior.h"

#include "Gameplay/AI/NGAIController.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"

namespace
{
	constexpr int32 MaxTransitionsPerPump = 16;

	TAutoConsoleVariable<int32> CVarDebugAIGraph(
		TEXT("ng.ai.DebugGraph"),
		0,
		TEXT("Draw active C++ AI Graph VM states above bots (0=off, 1=on)."),
		ECVF_Cheat);
}

void FNGAIGraphLaneContext::PostEvent(FName EventName) const
{
	if (Behavior)
	{
		Behavior->PostEvent(LaneName, EventName);
	}
}

void FNGAIGraphLaneContext::PostEventToLane(FName TargetLane, FName EventName) const
{
	if (Behavior)
	{
		Behavior->PostEvent(TargetLane, EventName);
	}
}

float FNGAIGraphLaneContext::GetTimeInState() const
{
	return Behavior ? Behavior->GetTimeInState(LaneName) : 0.f;
}

bool FNGAIGraphLaneContext::IsStillActive() const
{
	return Behavior && Behavior->IsLaneStateActive(LaneName, StateName, StateRunSerial);
}

FNGAIGraphLaneBuilder& FNGAIGraphLaneBuilder::SetInitialState(FName StateName)
{
	Lane.InitialState = StateName;
	return *this;
}

FNGAIGraphLaneBuilder& FNGAIGraphLaneBuilder::AddState(
	FName StateName,
	TFunction<void(FNGAIGraphLaneContext&)> OnEnter,
	TFunction<void(FNGAIGraphLaneContext&, float)> OnTick,
	TFunction<void(FNGAIGraphLaneContext&, FName)> OnExit)
{
	FNGAIGraphNodeDef Node;
	Node.Name = StateName;
	Node.OnEnter = MoveTemp(OnEnter);
	Node.OnTick = MoveTemp(OnTick);
	Node.OnExit = MoveTemp(OnExit);
	AddNodeInternal(MoveTemp(Node));
	return *this;
}

FNGAIGraphLaneBuilder& FNGAIGraphLaneBuilder::AddWaitState(
	FName StateName,
	float DurationSeconds,
	FName CompletedEvent)
{
	FNGAIGraphNodeDef Node;
	Node.Name = StateName;
	Node.WaitDuration = FMath::Max(0.f, DurationSeconds);
	Node.WaitEvent = CompletedEvent.IsNone() ? NGAIEvents::Succeeded : CompletedEvent;
	AddNodeInternal(MoveTemp(Node));
	return *this;
}

FNGAIGraphLaneBuilder& FNGAIGraphLaneBuilder::AddTransition(
	FName FromState,
	FName Event,
	FName ToState,
	TFunction<bool(const ANGAIController&)> Guard,
	bool bAllowSelfTransition)
{
	FNGAIGraphTransitionDef Def;
	Def.FromState = FromState;
	Def.Event = Event;
	Def.ToState = ToState;
	Def.Guard = MoveTemp(Guard);
	Def.bAllowSelfTransition = bAllowSelfTransition;
	Lane.Transitions.Add(MoveTemp(Def));
	return *this;
}

FNGAIGraphLaneBuilder& FNGAIGraphLaneBuilder::AddAnyTransition(
	FName Event,
	FName ToState,
	TFunction<bool(const ANGAIController&)> Guard,
	bool bAllowSelfTransition)
{
	return AddTransition(NAME_None, Event, ToState, MoveTemp(Guard), bAllowSelfTransition);
}

void FNGAIGraphLaneBuilder::AddNodeInternal(FNGAIGraphNodeDef&& Node)
{
	if (!Lane.Nodes.Contains(Node.Name))
	{
		Lane.NodeOrder.Add(Node.Name);
	}
	if (Lane.InitialState.IsNone())
	{
		Lane.InitialState = Node.Name;
	}
	const FName NodeName = Node.Name;
	Lane.Nodes.Add(NodeName, MoveTemp(Node));
}

FNGAIGraphLaneBuilder UNGAIGraphBehavior::AddLane(FName LaneName)
{
	if (FNGAIGraphLane* Existing = FindLane(LaneName))
	{
		return FNGAIGraphLaneBuilder(*Existing);
	}
	FNGAIGraphLane& Created = Lanes.AddDefaulted_GetRef();
	Created.Name = LaneName;
	return FNGAIGraphLaneBuilder(Created);
}

void UNGAIGraphBehavior::EnsureGraphBuilt()
{
	if (bGraphBuilt) return;
	bGraphBuilt = true;
	Lanes.Reset();
	BuildGraph();
}

void UNGAIGraphBehavior::StartNativeBehavior(ANGAIController* InController)
{
	StopNativeBehavior();
	if (!IsValid(InController)) return;

	SetControllerContext(InController);
	EnsureGraphBuilt();
	++RunSerial;
	bGraphRunning = true;
	bPumpScheduled = false;

	for (FNGAIGraphLane& Lane : Lanes)
	{
		Lane.PendingEvents.Reset();
		Lane.LastEvent = NAME_None;
		Lane.bRunning = true;
		if (!Lane.InitialState.IsNone())
		{
			EnterLaneState(Lane, Lane.InitialState);
		}
	}

	OnGraphStarted();
}

void UNGAIGraphBehavior::StopNativeBehavior()
{
	++RunSerial;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EventPumpTimer);
		for (FNGAIGraphLane& Lane : Lanes)
		{
			World->GetTimerManager().ClearTimer(Lane.WaitTimerHandle);
		}
	}
	bPumpScheduled = false;

	if (bGraphRunning)
	{
		bGraphRunning = false;
		OnGraphStopped();
		static const FName StopEvent(TEXT("Stop"));
		for (FNGAIGraphLane& Lane : Lanes)
		{
			Lane.PendingEvents.Reset();
			ExitLaneState(Lane, StopEvent);
			Lane.bRunning = false;
		}
	}

	SetControllerContext(nullptr);
}

void UNGAIGraphBehavior::TickNativeBehavior(float DeltaTime)
{
	if (!bGraphRunning || !IsValid(GetController())) return;

	OnGraphTick(DeltaTime);

	for (FNGAIGraphLane& Lane : Lanes)
	{
		if (!Lane.bRunning || Lane.ActiveState.IsNone()) continue;
		FNGAIGraphNodeDef* Node = Lane.Nodes.Find(Lane.ActiveState);
		if (!Node) continue;

		if (Node->ActionInstanceIndex != INDEX_NONE && ManagedActionStates.IsValidIndex(Node->ActionInstanceIndex))
		{
			if (UNGAIActionState* Action = ManagedActionStates[Node->ActionInstanceIndex])
			{
				Action->NativeTick(DeltaTime);
			}
		}
		else if (Node->OnTick)
		{
			FNGAIGraphLaneContext Ctx{this, GetController(), Lane.Name, Lane.ActiveState, Lane.StateRunSerial};
			Node->OnTick(Ctx, DeltaTime);
		}
	}

	if (CVarDebugAIGraph.GetValueOnGameThread() > 0)
	{
		DrawDebugOverlay();
	}
}

FName UNGAIGraphBehavior::GetActiveState(FName LaneName) const
{
	const FNGAIGraphLane* Lane = FindLane(LaneName);
	return Lane ? Lane->ActiveState : NAME_None;
}

float UNGAIGraphBehavior::GetTimeInState(FName LaneName) const
{
	const FNGAIGraphLane* Lane = FindLane(LaneName);
	if (!Lane || !Lane->bRunning || Lane->ActiveState.IsNone()) return 0.f;
	return static_cast<float>(FMath::Max(0., GetCurrentTime() - Lane->StateEnterTime));
}

bool UNGAIGraphBehavior::IsLaneStateActive(FName LaneName, FName StateName, uint64 ExpectedSerial) const
{
	const FNGAIGraphLane* Lane = FindLane(LaneName);
	return bGraphRunning && Lane && Lane->bRunning
		&& Lane->ActiveState == StateName
		&& Lane->StateRunSerial == ExpectedSerial;
}

void UNGAIGraphBehavior::PostEvent(FName LaneName, FName EventName)
{
	if (!bGraphRunning || EventName.IsNone()) return;
	FNGAIGraphLane* Lane = FindLane(LaneName);
	if (!Lane || !Lane->bRunning) return;
	Lane->PendingEvents.Add(EventName);
	ScheduleEventPump();
}

void UNGAIGraphBehavior::PostEventAll(FName EventName)
{
	if (!bGraphRunning || EventName.IsNone()) return;
	bool bQueuedAny = false;
	for (FNGAIGraphLane& Lane : Lanes)
	{
		if (!Lane.bRunning) continue;
		Lane.PendingEvents.Add(EventName);
		bQueuedAny = true;
	}
	if (bQueuedAny)
	{
		ScheduleEventPump();
	}
}

void UNGAIGraphBehavior::ScheduleEventPump()
{
	if (bPumpScheduled || !bGraphRunning) return;
	UWorld* World = GetWorld();
	if (!World) return;

	bPumpScheduled = true;
	const uint64 ScheduledRun = RunSerial;
	EventPumpTimer = World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateWeakLambda(this, [this, ScheduledRun]()
		{
			if (!bGraphRunning || ScheduledRun != RunSerial) return;
			bPumpScheduled = false;
			FlushPendingEvents();
		}));
}

void UNGAIGraphBehavior::FlushPendingEvents()
{
	if (!bGraphRunning || !IsValid(GetController())) return;

	int32 Processed = 0;
	bool bHadWork = true;
	while (bHadWork && bGraphRunning && Processed < MaxTransitionsPerPump)
	{
		bHadWork = false;
		for (FNGAIGraphLane& Lane : Lanes)
		{
			if (!Lane.bRunning || Lane.PendingEvents.IsEmpty()) continue;
			const FName NextEvent = Lane.PendingEvents[0];
			Lane.PendingEvents.RemoveAt(0);
			bHadWork = true;
			++Processed;
			ProcessLaneEvent(Lane, NextEvent);
			if (!bGraphRunning || Processed >= MaxTransitionsPerPump) break;
		}
	}

	if (Processed >= MaxTransitionsPerPump)
	{
		UE_LOG(LogTemp, Warning, TEXT("AI Graph VM %s hit MaxTransitionsPerPump (%d); deferring remaining events."),
			*GetName(), MaxTransitionsPerPump);
		for (const FNGAIGraphLane& Lane : Lanes)
		{
			if (!Lane.PendingEvents.IsEmpty())
			{
				ScheduleEventPump();
				break;
			}
		}
	}
}

void UNGAIGraphBehavior::ProcessLaneEvent(FNGAIGraphLane& Lane, FName EventName)
{
	const ANGAIController* Controller = GetController();
	if (!Controller || !Lane.bRunning) return;

	const FNGAIGraphTransitionDef* Matched = nullptr;
	// Specific state transitions take priority over wildcard (Any) transitions.
	for (const FNGAIGraphTransitionDef& Transition : Lane.Transitions)
	{
		if (Transition.FromState == Lane.ActiveState && Transition.Event == EventName)
		{
			if (!Transition.bAllowSelfTransition && Transition.ToState == Lane.ActiveState) continue;
			if (!Transition.Guard || Transition.Guard(*Controller))
			{
				Matched = &Transition;
				break;
			}
		}
	}

	if (!Matched)
	{
		for (const FNGAIGraphTransitionDef& Transition : Lane.Transitions)
		{
			if (Transition.FromState.IsNone() && Transition.Event == EventName)
			{
				if (!Transition.bAllowSelfTransition && Transition.ToState == Lane.ActiveState) continue;
				if (!Transition.Guard || Transition.Guard(*Controller))
				{
					Matched = &Transition;
					break;
				}
			}
		}
	}

	if (!Matched) return;

	if (!Lane.Nodes.Contains(Matched->ToState))
	{
		UE_LOG(LogTemp, Warning, TEXT("AI Graph VM %s lane %s transition target %s does not exist."),
			*GetName(), *Lane.Name.ToString(), *Matched->ToState.ToString());
		return;
	}

	Lane.LastEvent = EventName;
	ExitLaneState(Lane, EventName);
	EnterLaneState(Lane, Matched->ToState);
}

void UNGAIGraphBehavior::EnterLaneState(FNGAIGraphLane& Lane, FName StateName)
{
	FNGAIGraphNodeDef* Node = Lane.Nodes.Find(StateName);
	ANGAIController* Controller = GetController();
	if (!Node || !Controller) return;

	Lane.ActiveState = StateName;
	Lane.StateEnterTime = GetCurrentTime();
	++Lane.StateRunSerial;
	const uint64 ActiveSerial = Lane.StateRunSerial;
	const FName LaneName = Lane.Name;

	if (Node->ActionClass)
	{
		if (UNGAIActionState* Action = ResolveActionInstance(Lane, *Node))
		{
			Action->BindNativeHost(Controller, FNGAIActionTransitionDelegate::CreateWeakLambda(
				this, [this, LaneName, StateName, ActiveSerial](FName EventName)
				{
					if (IsLaneStateActive(LaneName, StateName, ActiveSerial))
					{
						PostEvent(LaneName, EventName);
					}
				}));
			if (Node->ConfigureAction)
			{
				Node->ConfigureAction(*Action, *Controller);
			}
			Action->Enter();
		}
		return;
	}

	if (Node->WaitDuration >= 0.f)
	{
		const FName CompletedEvent = Node->WaitEvent;
		if (UWorld* World = GetWorld())
		{
			if (Node->WaitDuration <= KINDA_SMALL_NUMBER)
			{
				PostEvent(LaneName, CompletedEvent);
			}
			else
			{
				World->GetTimerManager().SetTimer(
					Lane.WaitTimerHandle,
					FTimerDelegate::CreateWeakLambda(this, [this, LaneName, StateName, ActiveSerial, CompletedEvent]()
					{
						if (IsLaneStateActive(LaneName, StateName, ActiveSerial))
						{
							PostEvent(LaneName, CompletedEvent);
						}
					}),
					Node->WaitDuration,
					false);
			}
		}
		return;
	}

	if (Node->OnEnter)
	{
		FNGAIGraphLaneContext Ctx{this, Controller, LaneName, StateName, ActiveSerial};
		Node->OnEnter(Ctx);
	}
}

void UNGAIGraphBehavior::ExitLaneState(FNGAIGraphLane& Lane, FName ExitEvent)
{
	if (Lane.ActiveState.IsNone()) return;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Lane.WaitTimerHandle);
	}

	const FName LeavingState = Lane.ActiveState;
	const uint64 LeavingSerial = Lane.StateRunSerial;
	Lane.ActiveState = NAME_None;
	++Lane.StateRunSerial;

	FNGAIGraphNodeDef* Node = Lane.Nodes.Find(LeavingState);
	if (!Node) return;

	if (Node->ActionInstanceIndex != INDEX_NONE && ManagedActionStates.IsValidIndex(Node->ActionInstanceIndex))
	{
		if (UNGAIActionState* Action = ManagedActionStates[Node->ActionInstanceIndex])
		{
			Action->Exit(ExitEvent);
			Action->ClearNativeHost();
		}
		return;
	}

	if (Node->OnExit)
	{
		FNGAIGraphLaneContext Ctx{this, GetController(), Lane.Name, LeavingState, LeavingSerial};
		Node->OnExit(Ctx, ExitEvent);
	}
}

UNGAIActionState* UNGAIGraphBehavior::ResolveActionInstance(FNGAIGraphLane& Lane, FNGAIGraphNodeDef& Node)
{
	if (Node.ActionInstanceIndex != INDEX_NONE && ManagedActionStates.IsValidIndex(Node.ActionInstanceIndex))
	{
		if (UNGAIActionState* Existing = ManagedActionStates[Node.ActionInstanceIndex];
			IsValid(Existing) && Existing->GetClass() == Node.ActionClass)
		{
			return Existing;
		}
	}

	if (!Node.ActionClass) return nullptr;
	UNGAIActionState* Created = NewObject<UNGAIActionState>(this, Node.ActionClass);
	if (!Created) return nullptr;

	if (Node.ActionInstanceIndex != INDEX_NONE && ManagedActionStates.IsValidIndex(Node.ActionInstanceIndex))
	{
		ManagedActionStates[Node.ActionInstanceIndex] = Created;
	}
	else
	{
		Node.ActionInstanceIndex = ManagedActionStates.Add(Created);
	}
	return Created;
}

FNGAIGraphLane* UNGAIGraphBehavior::FindLane(FName LaneName)
{
	for (FNGAIGraphLane& Lane : Lanes)
	{
		if (Lane.Name == LaneName) return &Lane;
	}
	return nullptr;
}

const FNGAIGraphLane* UNGAIGraphBehavior::FindLane(FName LaneName) const
{
	for (const FNGAIGraphLane& Lane : Lanes)
	{
		if (Lane.Name == LaneName) return &Lane;
	}
	return nullptr;
}

double UNGAIGraphBehavior::GetCurrentTime() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.;
}

FString UNGAIGraphBehavior::ExportGraphMermaid() const
{
	if (!bGraphBuilt)
	{
		const_cast<UNGAIGraphBehavior*>(this)->EnsureGraphBuilt();
	}

	FString Output = TEXT("stateDiagram-v2\n");
	for (int32 LaneIdx = 0; LaneIdx < Lanes.Num(); ++LaneIdx)
	{
		const FNGAIGraphLane& Lane = Lanes[LaneIdx];
		Output += FString::Printf(TEXT("    state %s {\n"), *Lane.Name.ToString());
		if (!Lane.InitialState.IsNone())
		{
			Output += FString::Printf(TEXT("        [*] --> %s\n"), *Lane.InitialState.ToString());
		}
		for (const FNGAIGraphTransitionDef& Transition : Lane.Transitions)
		{
			const FString FromStr = Transition.FromState.IsNone() ? TEXT("*") : Transition.FromState.ToString();
			Output += FString::Printf(TEXT("        %s --> %s : %s\n"),
				*FromStr, *Transition.ToState.ToString(), *Transition.Event.ToString());
		}
		Output += TEXT("    }\n");
		if (LaneIdx + 1 < Lanes.Num())
		{
			Output += TEXT("    --\n");
		}
	}
	return Output;
}

FString UNGAIGraphBehavior::GetGraphDebugSummary() const
{
	FString Summary = FString::Printf(TEXT("[%s]"), *GetClass()->GetName());
	for (const FNGAIGraphLane& Lane : Lanes)
	{
		const float Elapsed = GetTimeInState(Lane.Name);
		Summary += FString::Printf(TEXT(" %s=%s(%.1fs, ev=%s)"),
			*Lane.Name.ToString(),
			*Lane.ActiveState.ToString(),
			Elapsed,
			*Lane.LastEvent.ToString());
	}
	return Summary;
}

void UNGAIGraphBehavior::DrawDebugOverlay() const
{
#if ENABLE_DRAW_DEBUG
	const ANGAIController* Controller = GetController();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const UWorld* World = GetWorld();
	if (!Pawn || !World) return;

	const FVector Anchor = Pawn->GetActorLocation() + FVector(0.f, 0.f, 125.f);
	DrawDebugString(World, Anchor, GetGraphDebugSummary(), nullptr, FColor::Cyan, 0.f, true, 1.0f);
#endif
}
