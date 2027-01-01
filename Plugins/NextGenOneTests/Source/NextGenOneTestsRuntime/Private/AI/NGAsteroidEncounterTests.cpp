#include "CQTest.h"
#include "Components/ActorTestSpawner.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "Gameplay/AI/Memory/NGAIMemoryComponent.h"
#include "Gameplay/AI/NGAIController.h"
#include "Gameplay/AI/NGAsteroidEncounter.h"
#include "Gameplay/AI/NGBotCharacter.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Combat/NGDamage.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "Gameplay/Teams/NGTeamComponent.h"
#include "GameFramework/PlayerController.h"

#if WITH_DEV_AUTOMATION_TESTS

TEST_CLASS(FNGAsteroidEncounterTests, "NextGenOne.AI.AsteroidEncounter")
{
	FActorTestSpawner Spawner;

	static void InitLivingPawn(ANextgenonePlayerState& PS, APawn& Pawn, FName TeamName)
	{
		if (auto* Team = UNGTeamComponent::Find(&PS))
		{
			Team->SetTeamName(TeamName);
		}
		if (auto* ASC = Cast<UNGAbilitySystemComponent>(PS.GetAbilitySystemComponent()))
		{
			ASC->InitAbilityActorInfo(&PS, &Pawn);
			ASC->SetNumericAttributeBase(UNGHealthSet::GetMaxHealthAttribute(), 100.f);
			ASC->SetNumericAttributeBase(UNGHealthSet::GetHealthAttribute(), 100.f);
			ASC->SetNumericAttributeBase(UNGHealthSet::GetMaxShieldAttribute(), 0.f);
			ASC->SetNumericAttributeBase(UNGHealthSet::GetShieldAttribute(), 0.f);
		}
	}

	TEST_METHOD(FriendlyFire_BlocksSameTeamDamage_AndAllowsHostileDamage)
	{
		auto& PlayerPC = Spawner.SpawnActor<APlayerController>();
		auto& PlayerPS = Spawner.SpawnActor<ANextgenonePlayerState>();
		auto& PlayerPawn = Spawner.SpawnActor<ANextgenoneCharacter>();
		PlayerPC.PlayerState = &PlayerPS;
		PlayerPC.Possess(&PlayerPawn);
		InitLivingPawn(PlayerPS, PlayerPawn, TEXT("Players"));

		auto& AllyAI = Spawner.SpawnActor<ANGAIController>();
		auto& AllyPS = Spawner.SpawnActor<ANextgenonePlayerState>();
		auto& AllyPawn = Spawner.SpawnActor<ANGBotCharacter>();
		AllyAI.PlayerState = &AllyPS;
		AllyAI.Possess(&AllyPawn);
		InitLivingPawn(AllyPS, AllyPawn, TEXT("Players"));

		auto& RaiderAI = Spawner.SpawnActor<ANGAIController>();
		auto& RaiderPS = Spawner.SpawnActor<ANextgenonePlayerState>();
		auto& RaiderPawn = Spawner.SpawnActor<ANGBotCharacter>();
		RaiderAI.PlayerState = &RaiderPS;
		RaiderAI.Possess(&RaiderPawn);
		InitLivingPawn(RaiderPS, RaiderPawn, TEXT("Raiders"));

		UAbilitySystemComponent* PlayerASC = PlayerPS.GetAbilitySystemComponent();
		ASSERT_THAT(IsNotNull(PlayerASC));

		ASSERT_THAT(IsFalse(NGDamage::ApplyToPawn(&AllyPawn, PlayerASC, 25.f)));
		ASSERT_THAT(IsNear(100.f, AllyPS.GetAbilitySystemComponent()->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()), 0.01f));

		ASSERT_THAT(IsTrue(NGDamage::ApplyToPawn(&RaiderPawn, PlayerASC, 25.f)));
		ASSERT_THAT(IsTrue(RaiderPS.GetAbilitySystemComponent()->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()) < 100.f));
	}

	TEST_METHOD(SquadAlert_NotifiesNearbyAlliesOfHostileContact)
	{
		auto& PlayerPC = Spawner.SpawnActor<APlayerController>();
		auto& PlayerPS = Spawner.SpawnActor<ANextgenonePlayerState>();
		auto& PlayerPawn = Spawner.SpawnActor<ANextgenoneCharacter>();
		PlayerPC.PlayerState = &PlayerPS;
		PlayerPC.Possess(&PlayerPawn);
		PlayerPawn.SetActorLocation(FVector::ZeroVector);
		InitLivingPawn(PlayerPS, PlayerPawn, TEXT("Players"));

		auto& CompanionAI = Spawner.SpawnActor<ANGAIController>();
		auto& CompanionPS = Spawner.SpawnActor<ANextgenonePlayerState>();
		auto& CompanionPawn = Spawner.SpawnActor<ANGBotCharacter>();
		CompanionAI.PlayerState = &CompanionPS;
		CompanionAI.Possess(&CompanionPawn);
		CompanionPawn.SetActorLocation(FVector(300.f, 0.f, 0.f));
		InitLivingPawn(CompanionPS, CompanionPawn, TEXT("Players"));
		CompanionAI.GetMemory()->SetEnabled(true);

		auto& RaiderAI = Spawner.SpawnActor<ANGAIController>();
		auto& RaiderPS = Spawner.SpawnActor<ANextgenonePlayerState>();
		auto& RaiderPawn = Spawner.SpawnActor<ANGBotCharacter>();
		RaiderAI.PlayerState = &RaiderPS;
		RaiderAI.Possess(&RaiderPawn);
		RaiderPawn.SetActorLocation(FVector(1200.f, 0.f, 0.f));
		InitLivingPawn(RaiderPS, RaiderPawn, TEXT("Raiders"));

		ASSERT_THAT(IsNull(CompanionAI.GetMemory()->GetTarget()));
		UNGAIMemoryComponent::NotifySquadOfHostile(&PlayerPawn, &RaiderPawn, 2000.f);
		const FNGTargetMemory* AlertedTarget = CompanionAI.GetMemory()->GetTarget();
		ASSERT_THAT(IsNotNull(AlertedTarget));
		ASSERT_THAT(AreEqual(static_cast<AActor*>(&RaiderPawn), AlertedTarget->Actor.Get()));
	}

	TEST_METHOD(AsteroidEncounter_SpawnsCompanionsOnPlayerTeam_AndHostileRaiderGang)
	{
		auto& PlayerPC = Spawner.SpawnActor<APlayerController>();
		auto& PlayerPS = Spawner.SpawnActor<ANextgenonePlayerState>();
		auto& PlayerPawn = Spawner.SpawnActor<ANextgenoneCharacter>();
		PlayerPC.PlayerState = &PlayerPS;
		PlayerPC.Possess(&PlayerPawn);
		PlayerPawn.SetActorLocation(FVector(0.f, 0.f, 200.f));
		InitLivingPawn(PlayerPS, PlayerPawn, TEXT("Players"));

		auto& Encounter = Spawner.SpawnActor<ANGAsteroidEncounter>();
		Encounter.bAutoSpawnOnPlayerReady = false;
		Encounter.CompanionBotClass = ANGBotCharacter::StaticClass();
		Encounter.GangBotClass = ANGBotCharacter::StaticClass();
		Encounter.CompanionCount = 2;
		Encounter.GangCount = 3;
		Encounter.GangTeamName = TEXT("Raiders");
		Encounter.GangEncounterDistance = 2000.f;

		ASSERT_THAT(IsTrue(Encounter.SpawnEncounterForPawn(&PlayerPawn)));
		ASSERT_THAT(IsTrue(Encounter.HasSpawned()));
		ASSERT_THAT(AreEqual(2, Encounter.GetSpawnedCompanions().Num()));
		ASSERT_THAT(AreEqual(3, Encounter.GetSpawnedGang().Num()));

		for (const auto& WeakCompanion : Encounter.GetSpawnedCompanions())
		{
			const ANGBotCharacter* Companion = WeakCompanion.Get();
			ASSERT_THAT(IsNotNull(Companion));
			ASSERT_THAT(IsTrue(Companion->ShouldEscortLeader()));
			ASSERT_THAT(AreEqual(FName(TEXT("Players")), Companion->GetInitialTeamName()));
		}

		for (const auto& WeakRaider : Encounter.GetSpawnedGang())
		{
			const ANGBotCharacter* Raider = WeakRaider.Get();
			ASSERT_THAT(IsNotNull(Raider));
			ASSERT_THAT(IsFalse(Raider->ShouldEscortLeader()));
			ASSERT_THAT(AreEqual(FName(TEXT("Raiders")), Raider->GetInitialTeamName()));
			ASSERT_THAT(IsTrue(Raider->GetPatrolRadius() > 0.f));
		}
	}
};

#endif
