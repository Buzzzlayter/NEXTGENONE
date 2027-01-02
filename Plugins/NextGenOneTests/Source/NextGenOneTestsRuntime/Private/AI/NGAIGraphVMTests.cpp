#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "Gameplay/AI/Behaviors/NGAlliedRobotBehavior.h"
#include "Gameplay/AI/Behaviors/NGSkirmisherEnemyBehavior.h"
#include "Gameplay/AI/NGAIController.h"

#if WITH_DEV_AUTOMATION_TESTS

TEST_CLASS(FNGAIGraphVMTests, "NextGenOne.AI.GraphVM")
{
	FActorTestSpawner Spawner;
	ANGAIController* Controller = nullptr;

	BEFORE_EACH()
	{
		Controller = &Spawner.SpawnActor<ANGAIController>();
	}

	TEST_METHOD(AlliedRobotBehavior_StartsInInitialStates_AndExportsMermaidTopology)
	{
		auto* Behavior = NewObject<UNGAlliedRobotBehavior>(Controller);
		ASSERT_THAT(IsNotNull(Behavior));
		ASSERT_THAT(IsTrue(Behavior->UsesNativeGraph()));

		Behavior->StartNativeBehavior(Controller);
		ASSERT_THAT(IsTrue(Behavior->IsGraphRunning()));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateStandby, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateCombatIdle, Behavior->GetActiveState(NGAlliedRobotGraph::LaneCombat)));

		const FString Mermaid = Behavior->ExportGraphMermaid();
		ASSERT_THAT(IsTrue(Mermaid.Contains(TEXT("stateDiagram-v2"))));
		ASSERT_THAT(IsTrue(Mermaid.Contains(TEXT("state Locomotion"))));
		ASSERT_THAT(IsTrue(Mermaid.Contains(TEXT("state Combat"))));
		ASSERT_THAT(IsTrue(Mermaid.Contains(TEXT("EscortLeader"))));
		ASSERT_THAT(IsTrue(Mermaid.Contains(TEXT("FireBurst"))));

		const FString Summary = Behavior->GetGraphDebugSummary();
		ASSERT_THAT(IsTrue(Summary.Contains(TEXT("Locomotion=Standby"))));
		ASSERT_THAT(IsTrue(Summary.Contains(TEXT("Combat=CombatIdle"))));

		Behavior->StopNativeBehavior();
		ASSERT_THAT(IsFalse(Behavior->IsGraphRunning()));
		ASSERT_THAT(AreEqual(FName(NAME_None), Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(FName(NAME_None), Behavior->GetActiveState(NGAlliedRobotGraph::LaneCombat)));
	}

	TEST_METHOD(AlliedRobotBehavior_ParallelLanes_ProcessQueuedEventsIndependently)
	{
		auto* Behavior = NewObject<UNGAlliedRobotBehavior>(Controller);
		Behavior->StartNativeBehavior(Controller);

		// Queue events on both lanes asynchronously (not applied until flush/next tick).
		Behavior->PostEvent(NGAlliedRobotGraph::LaneLocomotion, NGAlliedRobotGraph::EvLeaderMoved);
		Behavior->PostEvent(NGAlliedRobotGraph::LaneCombat, NGAlliedRobotGraph::EvEngageTarget);

		// Still in initial states before pump (proves async non-reentrant queueing).
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateStandby, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateCombatIdle, Behavior->GetActiveState(NGAlliedRobotGraph::LaneCombat)));

		Behavior->FlushPendingEvents();

		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateEscortLeader, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateFireBurst, Behavior->GetActiveState(NGAlliedRobotGraph::LaneCombat)));

		// TargetLost on Combat moves Combat to FireCooldown while Locomotion remains EscortLeader.
		Behavior->PostEvent(NGAlliedRobotGraph::LaneCombat, NGAlliedRobotGraph::EvTargetLost);
		Behavior->FlushPendingEvents();

		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateEscortLeader, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateFireCooldown, Behavior->GetActiveState(NGAlliedRobotGraph::LaneCombat)));

		Behavior->StopNativeBehavior();
	}

	TEST_METHOD(AlliedRobotBehavior_StopBeforeFlush_DiscardsPendingEvents)
	{
		auto* Behavior = NewObject<UNGAlliedRobotBehavior>(Controller);
		Behavior->StartNativeBehavior(Controller);

		Behavior->PostEvent(NGAlliedRobotGraph::LaneLocomotion, NGAlliedRobotGraph::EvLeaderMoved);
		Behavior->StopNativeBehavior();
		Behavior->FlushPendingEvents();

		ASSERT_THAT(IsFalse(Behavior->IsGraphRunning()));
		ASSERT_THAT(AreEqual(FName(NAME_None), Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(FName(NAME_None), Behavior->GetActiveState(NGAlliedRobotGraph::LaneCombat)));
	}

	TEST_METHOD(AlliedRobotBehavior_PingOrders_SwitchBetweenGuardAttackAndRecall)
	{
		auto* Behavior = NewObject<UNGAlliedRobotBehavior>(Controller);
		Behavior->StartNativeBehavior(Controller);

		Behavior->ReceivePingOrder(ENGAlliedRobotOrder::GuardLocation, nullptr, FVector(500.f, 0.f, 0.f), nullptr);
		Behavior->FlushPendingEvents();
		ASSERT_THAT(AreEqual(ENGAlliedRobotOrder::GuardLocation, Behavior->GetActiveOrder()));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateMoveToOrder, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));

		Behavior->ReceivePingOrder(ENGAlliedRobotOrder::AttackTarget, nullptr, FVector(900.f, 0.f, 0.f), Controller);
		Behavior->FlushPendingEvents();
		ASSERT_THAT(AreEqual(ENGAlliedRobotOrder::AttackTarget, Behavior->GetActiveOrder()));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateAdvanceToTarget, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));

		Behavior->ReceivePingOrder(ENGAlliedRobotOrder::FollowLeader, nullptr, FVector::ZeroVector, nullptr);
		Behavior->FlushPendingEvents();
		ASSERT_THAT(AreEqual(ENGAlliedRobotOrder::FollowLeader, Behavior->GetActiveOrder()));
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateEscortLeader, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));

		// Verify Jetpack equip/leap and TacticalStep transitions exist in the Locomotion lane.
		Behavior->PostEvent(NGAlliedRobotGraph::LaneLocomotion, NGAlliedRobotGraph::EvTacticalStep);
		Behavior->FlushPendingEvents();
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateTacticalStep, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));

		Behavior->PostEvent(NGAlliedRobotGraph::LaneLocomotion, NGAIEvents::Succeeded);
		Behavior->FlushPendingEvents();
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateStandby, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));

		Behavior->PostEvent(NGAlliedRobotGraph::LaneLocomotion, NGAlliedRobotGraph::EvJetpackLeap);
		Behavior->FlushPendingEvents();
		ASSERT_THAT(AreEqual(NGAlliedRobotGraph::StateJetpackLeap, Behavior->GetActiveState(NGAlliedRobotGraph::LaneLocomotion)));

		Behavior->StopNativeBehavior();
	}

	TEST_METHOD(SkirmisherEnemyBehavior_SupportsDodgeSprintFlankAndJetpackAssault)
	{
		auto* Enemy = NewObject<UNGSkirmisherEnemyBehavior>(Controller);
		ASSERT_THAT(IsNotNull(Enemy));
		ASSERT_THAT(IsTrue(Enemy->UsesNativeGraph()));

		Enemy->StartNativeBehavior(Controller);
		ASSERT_THAT(AreEqual(NGSkirmisherEnemyGraph::StateStandby, Enemy->GetActiveState(NGSkirmisherEnemyGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(NGSkirmisherEnemyGraph::StateCombatIdle, Enemy->GetActiveState(NGSkirmisherEnemyGraph::LaneCombat)));

		Enemy->PostEvent(NGSkirmisherEnemyGraph::LaneLocomotion, NGSkirmisherEnemyGraph::EvSprintFlank);
		Enemy->PostEvent(NGSkirmisherEnemyGraph::LaneCombat, NGSkirmisherEnemyGraph::EvEngageTarget);
		Enemy->FlushPendingEvents();
		ASSERT_THAT(AreEqual(NGSkirmisherEnemyGraph::StateSprintFlank, Enemy->GetActiveState(NGSkirmisherEnemyGraph::LaneLocomotion)));
		ASSERT_THAT(AreEqual(NGSkirmisherEnemyGraph::StateFireBurst, Enemy->GetActiveState(NGSkirmisherEnemyGraph::LaneCombat)));

		Enemy->PostEvent(NGSkirmisherEnemyGraph::LaneLocomotion, NGSkirmisherEnemyGraph::EvDodgeRoll);
		Enemy->FlushPendingEvents();
		ASSERT_THAT(AreEqual(NGSkirmisherEnemyGraph::StateDodgeRoll, Enemy->GetActiveState(NGSkirmisherEnemyGraph::LaneLocomotion)));

		Enemy->PostEvent(NGSkirmisherEnemyGraph::LaneLocomotion, NGAIEvents::Succeeded);
		Enemy->FlushPendingEvents();
		ASSERT_THAT(AreEqual(NGSkirmisherEnemyGraph::StateStandby, Enemy->GetActiveState(NGSkirmisherEnemyGraph::LaneLocomotion)));

		Enemy->PostEvent(NGSkirmisherEnemyGraph::LaneLocomotion, NGSkirmisherEnemyGraph::EvJetpackLeap);
		Enemy->FlushPendingEvents();
		ASSERT_THAT(AreEqual(NGSkirmisherEnemyGraph::StateJetpackAssault, Enemy->GetActiveState(NGSkirmisherEnemyGraph::LaneLocomotion)));

		Enemy->StopNativeBehavior();
	}
};

#endif
