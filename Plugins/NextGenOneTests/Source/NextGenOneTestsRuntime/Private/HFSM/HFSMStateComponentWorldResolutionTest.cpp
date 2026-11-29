#include "HFSMStateComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GCFSMRootState.h"
#include "HFSMState.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHFSMStateComponentWorldResolutionTest, "UIModule.HFSM.StateComponentWorldResolution",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FHFSMStateComponentWorldResolutionTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game, false));
	if (!TestNotNull(TEXT("Test world exists"), World.Get()))
	{
		return false;
	}

	APlayerController* Controller = World->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("Test controller exists"), Controller))
	{
		World->DestroyWorld(false);
		return false;
	}

	TStrongObjectPtr<UGCFSMRootState> Root(UGCFSMRootState::MakeRootStateObject(Controller));
	Root->SetPaused(true);
	EGCFSMReplicatedExec Exec;
	UGCFSM* FSM = Root->MakeFSM(TEXT("WorldResolutionTest"), EGCFSMReplicationOptions::NonReplicated, Exec);
	TStrongObjectPtr<UHFSMState> State(Cast<UHFSMState>(UGCFSMState::MakeStateObject(
		FSM, UHFSMState::StaticClass(), false, 0.f, TEXT("WorldResolutionState"))));
	TStrongObjectPtr<UHFSMStateComponent> Component(NewObject<UHFSMStateComponent>(State.Get()));
	Component->Init(State.Get());

	TestTrue(TEXT("Default HFSMStateComponent requires world"), Component->RequiresWorld());
	TestEqual(TEXT("Component resolves live world dynamically"), Component->GetWorld(), World.Get());

	TWeakObjectPtr<UWorld> WeakWorld(World.Get());
	World->DestroyWorld(false);
	World.Reset();
	CollectGarbage(RF_NoFlags, true);

	TestFalse(TEXT("Destroyed world is collected"), WeakWorld.IsValid());
	TestNull(TEXT("Component does not retain stale world pointer after world destruction"), Component->GetWorld());

	return true;
}

#endif
