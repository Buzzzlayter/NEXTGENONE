#include "GCFSMRootState.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GCFSM.h"
#include "GCFSMSnapshot.h"
#include "GCFSMState.h"
#include "GCFSMSubsystem.h"
#include "GCFSMUtilities.h"
#include "Misc/AutomationTest.h"
#include "UObject/GarbageCollection.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGCFSMBaselineTest, "GCFSM.Lifecycle.Baseline",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FGCFSMBaselineTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game, false));
	if (!TestNotNull(TEXT("Test world exists"), World.Get()))
	{
		return false;
	}

	AActor* ContextActor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Test actor exists"), ContextActor))
	{
		World->DestroyWorld(false);
		return false;
	}

	UGCFSMRootState* Root = UGCFSMSubsystem::GetOrMakeRootStateFromContext(ContextActor);
	if (!TestNotNull(TEXT("Subsystem creates root state for actor context"), Root))
	{
		World->DestroyWorld(false);
		return false;
	}

	TestEqual(TEXT("GetRootStateFromContext returns created root"),
		UGCFSMSubsystem::GetRootStateFromContext(ContextActor), Root);
	TestEqual(TEXT("Utilities GetRootStateFromContext returns created root"),
		UGCFSMUtilities::GetRootStateFromContext(ContextActor, false), static_cast<UGCFSMState*>(Root));
	TestEqual(TEXT("Repeated GetOrMakeRootStateFromContext returns same root"),
		UGCFSMSubsystem::GetOrMakeRootStateFromContext(ContextActor), Root);

	EGCFSMReplicatedExec Exec;
	UGCFSM* FSM = Root->MakeFSM(TEXT("BaselineFSM"), EGCFSMReplicationOptions::NonReplicated, Exec);
	TestNotNull(TEXT("Root state creates child FSM"), FSM);
	TestTrue(TEXT("IsFSMRunning reports running FSM"),
		UGCFSMUtilities::IsFSMRunning(ContextActor, TEXT("BaselineFSM")));

	UGCFSMState* ChildState = UGCFSMState::MakeStateObject(
		FSM, UGCFSMState::StaticClass(), false, 0.f, TEXT("BaselineState"));
	TestNotNull(TEXT("Child state created"), ChildState);
	TestEqual(TEXT("Child state resolves root state"), ChildState->GetRootState(), Root);
	TestEqual(TEXT("Child state resolves context object"),
		ChildState->GetContextObject(), static_cast<UObject*>(ContextActor));
	TestEqual(TEXT("Child state resolves actor world"), ChildState->GetWorld(), World.Get());

	UGCFSMUtilities::PauseFSMs(ContextActor, true);
	TestTrue(TEXT("PauseFSMs pauses root state"), UGCFSMUtilities::AreFSMsPaused(ContextActor));
	UGCFSMUtilities::PauseFSMs(ContextActor, false);
	TestFalse(TEXT("PauseFSMs unpauses root state"), UGCFSMUtilities::AreFSMsPaused(ContextActor));

	UGCFSMUtilities::TriggerEvent(ContextActor, TEXT("TestEvent"),
		EGCFSMTriggerEventTargetPolicy::ContextObject, true, true,
		EGCFSMTriggerEventQueuePolicy::JustQueue, 0.f);
	TestFalse(TEXT("IsRestoringFSMSnapshot is false by default"),
		UGCFSMUtilities::IsRestoringFSMSnapshot(ContextActor));

	// A transient UObject outside any UWorld must survive unrelated world cleanup.
	TStrongObjectPtr<UGCFSMSnapshot> TransientContext(NewObject<UGCFSMSnapshot>(GetTransientPackage()));
	UGCFSMRootState* TransientRoot = UGCFSMSubsystem::GetOrMakeRootStateFromContext(TransientContext.Get());
	TestNotNull(TEXT("Subsystem creates root state for transient context"), TransientRoot);

	World->DestroyWorld(false);
	World.Reset();

	TestNull(TEXT("World cleanup removes world-owned actor root from subsystem"),
		UGCFSMSubsystem::GetRootStateFromContext(ContextActor, false));
	TestEqual(TEXT("World cleanup preserves transient context root"),
		UGCFSMSubsystem::GetRootStateFromContext(TransientContext.Get(), false), TransientRoot);

	// Marking the transient context as garbage allows PreGC cleanup + GC to remove the root.
	TWeakObjectPtr<UGCFSMSnapshot> WeakTransientContext(TransientContext.Get());
	TWeakObjectPtr<UGCFSMRootState> WeakTransientRoot(TransientRoot);
	TransientContext->MarkAsGarbage();
	TransientContext.Reset();
	CollectGarbage(RF_NoFlags, true);

	TestFalse(TEXT("Garbage-marked transient context is invalid"), WeakTransientContext.IsValid());
	TestFalse(TEXT("Orphaned root state is removed and garbage collected"), WeakTransientRoot.IsValid());

	return true;
}

#endif
