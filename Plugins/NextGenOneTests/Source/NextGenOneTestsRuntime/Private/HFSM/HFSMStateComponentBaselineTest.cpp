#include "HFSMStateComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GCFSMRootState.h"
#include "HFSMState.h"
#include "Misc/AssertionMacros.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHFSMStateComponentBaselineTest, "UIModule.HFSM.StateComponentBaseline",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FHFSMStateComponentBaselineTest::RunTest(const FString& Parameters)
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

	TStrongObjectPtr<UGCFSMRootState> WorldRoot(UGCFSMRootState::MakeRootStateObject(Controller));
	WorldRoot->SetPaused(true);
	EGCFSMReplicatedExec Exec;
	UGCFSM* WorldFSM = WorldRoot->MakeFSM(TEXT("WorldComponentTest"), EGCFSMReplicationOptions::NonReplicated, Exec);
	TStrongObjectPtr<UHFSMState> WorldState(Cast<UHFSMState>(UGCFSMState::MakeStateObject(
		WorldFSM, UHFSMState::StaticClass(), false, 0.f, TEXT("WorldComponentState"))));
	UHFSMStateComponent* WorldComponent = NewObject<UHFSMStateComponent>(WorldState.Get());
	WorldComponent->Init(WorldState.Get());

	TestEqual(TEXT("Component resolves state world"), WorldComponent->GetWorld(), World.Get());
	TestEqual(TEXT("Component resolves context owner"),
		WorldComponent->GetContextOwner(), static_cast<UObject*>(Controller));

	WorldComponent->Enter();
	WorldComponent->Tick(0.016f);
	WorldComponent->Exit(NAME_None);

	// World-less context must trigger the missing-world ensure on Enter().
	TStrongObjectPtr<UGameInstance> TransientContext(NewObject<UGameInstance>(GetTransientPackage()));
	TStrongObjectPtr<UGCFSMRootState> NoWorldRoot(UGCFSMRootState::MakeRootStateObject(TransientContext.Get()));
	NoWorldRoot->SetPaused(true);
	UGCFSM* NoWorldFSM = NoWorldRoot->MakeFSM(TEXT("NoWorldComponentTest"), EGCFSMReplicationOptions::NonReplicated, Exec);
	TStrongObjectPtr<UHFSMState> NoWorldState(Cast<UHFSMState>(UGCFSMState::MakeStateObject(
		NoWorldFSM, UHFSMState::StaticClass(), false, 0.f, TEXT("NoWorldComponentState"))));
	UHFSMStateComponent* NoWorldComponent = NewObject<UHFSMStateComponent>(NoWorldState.Get());
	NoWorldComponent->Init(NoWorldState.Get());

	TestNull(TEXT("Component with transient context has no world"), NoWorldComponent->GetWorld());

	bool bSawMissingWorldEnsure = false;
	TFunction<bool(const FEnsureHandlerArgs&)> PreviousHandler = SetEnsureHandler(
		[&bSawMissingWorldEnsure](const FEnsureHandlerArgs& Args)
		{
			if (FCString::Strcmp(Args.Message, TEXT("State component has no world.")) == 0)
			{
				bSawMissingWorldEnsure = true;
				return true;
			}
			return false;
		});
	NoWorldComponent->Enter();
	SetEnsureHandler(MoveTemp(PreviousHandler));

	TestTrue(TEXT("Entering component without world triggers missing-world ensure"), bSawMissingWorldEnsure);

	World->DestroyWorld(false);
	return true;
}

#endif
