#include "GCFSMRootState.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GCFSM.h"
#include "GCFSMSnapshot.h"
#include "GCFSMState.h"
#include "GCFSMSubsystem.h"
#include "GCFSMUtilities.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGCFSMPersistentLifecycleTest, "GCFSM.Lifecycle.Persistent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FGCFSMPersistentLifecycleTest::RunTest(const FString& Parameters)
{
	// 1. Context class eligibility checks.
	TestFalse(TEXT("AActor cannot be a persistent context"),
		UGCFSMSubsystem::CanUsePersistentContextClass(*AActor::StaticClass()));
	TestFalse(TEXT("UWorld cannot be a persistent context"),
		UGCFSMSubsystem::CanUsePersistentContextClass(*UWorld::StaticClass()));
	TestFalse(TEXT("UGCFSMState cannot be a persistent context"),
		UGCFSMSubsystem::CanUsePersistentContextClass(*UGCFSMState::StaticClass()));
	TestFalse(TEXT("UGCFSMBasicState cannot be a persistent context"),
		UGCFSMSubsystem::CanUsePersistentContextClass(*UGCFSMBasicState::StaticClass()));
	TestTrue(TEXT("UGameInstance can be a persistent context"),
		UGCFSMSubsystem::CanUsePersistentContextClass(*UGameInstance::StaticClass()));

	TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game, false));
	if (!TestNotNull(TEXT("Test world exists"), World.Get()))
	{
		return false;
	}

	// 2. World-owned contexts are rejected for persistent roots.
	AActor* WorldActor = World->SpawnActor<AActor>();
	TestNotNull(TEXT("Test actor exists"), WorldActor);
	TestNull(TEXT("Actor context is rejected for persistent root"),
		UGCFSMSubsystem::GetOrMakeRootStateFromContext(WorldActor, true));

	UGCFSMSnapshot* WorldOwnedObj = NewObject<UGCFSMSnapshot>(WorldActor);
	TestNull(TEXT("Object with UWorld outer is rejected for persistent root"),
		UGCFSMSubsystem::GetOrMakeRootStateFromContext(WorldOwnedObj, true));

	// 3. Valid persistent context survives world cleanup.
	TStrongObjectPtr<UGameInstance> PersistentContext(NewObject<UGameInstance>(GetTransientPackage()));
	UGCFSMRootState* PersistentRoot = UGCFSMSubsystem::GetOrMakeRootStateFromContext(PersistentContext.Get(), true);
	if (!TestNotNull(TEXT("Persistent root created for GameInstance"), PersistentRoot))
	{
		World->DestroyWorld(false);
		return false;
	}

	TestTrue(TEXT("Root reports IsPersistent() == true"), PersistentRoot->IsPersistent());
	TestFalse(TEXT("Root reports IsStopping() == false initially"), PersistentRoot->IsStopping());
	TestFalse(TEXT("Root reports HasRunningFSMs() == false initially"), PersistentRoot->HasRunningFSMs());
	TestFalse(TEXT("Root reports IsStopped() == false initially"), PersistentRoot->IsStopped());

	EGCFSMReplicatedExec Exec;
	UGCFSM* FSM = PersistentRoot->MakeFSM(TEXT("PersistentFlow"), EGCFSMReplicationOptions::NonReplicated, Exec);
	TestNotNull(TEXT("Persistent root creates child FSM"), FSM);
	TestTrue(TEXT("Persistent root reports HasRunningFSMs() == true"), PersistentRoot->HasRunningFSMs());

	World->DestroyWorld(false);
	World.Reset();

	TestEqual(TEXT("Persistent root survives world cleanup"),
		UGCFSMSubsystem::GetRootStateFromContext(PersistentContext.Get(), false), PersistentRoot);
	TestTrue(TEXT("Persistent child FSM remains running after world cleanup"),
		UGCFSMUtilities::IsFSMRunning(PersistentContext.Get(), TEXT("PersistentFlow")));

	// 4. Non-replicated LaunchFSM cannot change lifetime of an existing persistent root.
	UGCFSMUtilities::LaunchFSM(PersistentContext.Get(), TEXT("ShouldFailNonPersistent"),
		EGCFSMReplicationOptions::NonReplicated);
	TestTrue(TEXT("Existing root remains persistent after mismatched LaunchFSM"),
		PersistentRoot->IsPersistent());
	TestFalse(TEXT("Mismatched LaunchFSM did not start new FSM"),
		UGCFSMUtilities::IsFSMRunning(PersistentContext.Get(), TEXT("ShouldFailNonPersistent")));

	// 5. StopPersistentFSMs stops child FSMs and releases the empty persistent root.
	UGCFSMUtilities::StopPersistentFSMs(PersistentContext.Get());
	TestTrue(TEXT("Stopped root reports IsStopping() == true"), PersistentRoot->IsStopping());
	TestFalse(TEXT("Stopped root reports HasRunningFSMs() == false"), PersistentRoot->HasRunningFSMs());
	TestTrue(TEXT("Stopped root reports IsStopped() == true"), PersistentRoot->IsStopped());
	TestNull(TEXT("Subsystem releases empty persistent root after stop"),
		UGCFSMSubsystem::GetRootStateFromContext(PersistentContext.Get(), false));

	// 6. After stop completes, a new persistent root can be created on the same context.
	UGCFSMRootState* RelaunchedRoot = UGCFSMSubsystem::GetOrMakeRootStateFromContext(PersistentContext.Get(), true);
	TestNotNull(TEXT("New persistent root created after stop"), RelaunchedRoot);
	TestNotEqual(TEXT("Relaunched root is a fresh instance"), RelaunchedRoot, PersistentRoot);
	UGCFSMSubsystem::StopPersistentContexts(false);
	TestNull(TEXT("StopPersistentContexts(false) stops and releases persistent root"),
		UGCFSMSubsystem::GetRootStateFromContext(PersistentContext.Get(), false));

	// 7. LaunchFSM(Persistent) with missing graph or empty name does not leak an empty persistent root.
	UGCFSMUtilities::LaunchFSM(PersistentContext.Get(), NAME_None, EGCFSMReplicationOptions::Persistent);
	TestNull(TEXT("LaunchFSM(Persistent) with NAME_None does not leave a root"),
		UGCFSMSubsystem::GetRootStateFromContext(PersistentContext.Get(), false));

	AddExpectedError(TEXT("invalid FSM name NonExistentGraph in LaunchFSM call"),
		EAutomationExpectedErrorFlags::Contains, 1);
	UGCFSMUtilities::LaunchFSM(PersistentContext.Get(), TEXT("NonExistentGraph"), EGCFSMReplicationOptions::Persistent);
	TestNull(TEXT("LaunchFSM(Persistent) with missing graph releases empty root"),
		UGCFSMSubsystem::GetRootStateFromContext(PersistentContext.Get(), false));

	// 8. Existing non-persistent root rejects Persistent LaunchFSM.
	TStrongObjectPtr<UGCFSMSnapshot> NonPersistentContext(NewObject<UGCFSMSnapshot>(GetTransientPackage()));
	UGCFSMRootState* NonPersistentRoot = UGCFSMSubsystem::GetOrMakeRootStateFromContext(NonPersistentContext.Get(), false);
	TestNotNull(TEXT("Non-persistent root created"), NonPersistentRoot);
	TestFalse(TEXT("Non-persistent root reports IsPersistent() == false"), NonPersistentRoot->IsPersistent());

	UGCFSMUtilities::LaunchFSM(NonPersistentContext.Get(), TEXT("ShouldFailPersistent"),
		EGCFSMReplicationOptions::Persistent);
	TestFalse(TEXT("Non-persistent root remains non-persistent after mismatched LaunchFSM"),
		NonPersistentRoot->IsPersistent());

	NonPersistentContext->MarkAsGarbage();
	NonPersistentContext.Reset();
	PersistentContext->MarkAsGarbage();
	PersistentContext.Reset();
	CollectGarbage(RF_NoFlags, true);

	return true;
}

#endif
