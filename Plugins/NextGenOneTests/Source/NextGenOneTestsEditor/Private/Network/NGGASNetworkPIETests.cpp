#include "Network/NGGASNetworkPIETests.h"

#include "CQTest.h"
#include "Components/PIENetworkComponent.h"

#include "Gameplay/AbilitySystem/NGPlayerAbilitySystem.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "GameplayTags/NGGameplayTags.h"
#include "UObject/ConstructorHelpers.h"

ANGGASPIETestGameMode::ANGGASPIETestGameMode()
{
	PlayerStateClass = ANextgenonePlayerState::StaticClass();
	static ConstructorHelpers::FClassFinder<APawn> CharacterBP(TEXT("/Game/Gameplay/BP_NextgenoneCharacter"));
	DefaultPawnClass = CharacterBP.Succeeded()
		? CharacterBP.Class
		: TSubclassOf<APawn>(ANextgenoneCharacter::StaticClass());
}

#if ENABLE_PIE_NETWORK_TEST

// Editor-only Multiplayer PIE test verifying PlayerState ASC + Pawn avatar replication.
NETWORK_TEST_CLASS(FNGGASNetworkPIETests, "NextGenOne.Network.GAS")
{
	struct FNetworkGASState : public FBasePIENetworkComponentState
	{
		ANextgenonePlayerState* PlayerState = nullptr;
		ANextgenoneCharacter* Pawn = nullptr;
		ANextgenoneCharacter* InitialPawn = nullptr;
		uint32 InitialGeneration = 0;
		bool bAbilitiesReplicated = false;
	};

	FPIENetworkComponent<FNetworkGASState> Network{ TestRunner, TestCommandBuilder, bInitializing };

	BEFORE_ALL()
	{
		// Suppress OnlineSubsystemEOS startup errors when no local EOS artifact settings are configured.
		if (GEngine)
		{
			GEngine->Exec(nullptr, TEXT("log LogOnline Fatal"));
		}
	}

	AFTER_ALL()
	{
		if (GEngine)
		{
			GEngine->Exec(nullptr, TEXT("log LogOnline Log"));
		}
	}

	BEFORE_EACH()
	{
		FNetworkComponentBuilder<FNetworkGASState>()
			.WithClients(1)
			.WithGameInstanceClass(UGameInstance::StaticClass())
			.WithGameMode(ANGGASPIETestGameMode::StaticClass())
			.Build(Network);
	}

	TEST_METHOD(ClientReceivesPlayerStateASC_AndReplicatedAbilityGrant)
	{
		Network
			.UntilServer([this](FNetworkGASState& ServerState)
			{
				for (FConstPlayerControllerIterator It = ServerState.World->GetPlayerControllerIterator(); It; ++It)
				{
					APlayerController* PC = It->Get();
					if (PC && PC->GetPawn())
					{
						ServerState.PlayerState = PC->GetPlayerState<ANextgenonePlayerState>();
						ServerState.Pawn = Cast<ANextgenoneCharacter>(PC->GetPawn());
						break;
					}
				}
				return ServerState.PlayerState != nullptr && ServerState.Pawn != nullptr;
			})
			.ThenServer([this](FNetworkGASState& ServerState)
			{
				auto* ASC = Cast<UNGPlayerAbilitySystemComponent>(ServerState.PlayerState->GetAbilitySystemComponent());
				ASSERT_THAT(IsNotNull(ASC));
				ASSERT_THAT(AreEqual(static_cast<AActor*>(ServerState.Pawn), ASC->GetAvatarActor()));

				FNGAbilityGrant Grant;
				Grant.Ability = UGameplayAbility::StaticClass();
				Grant.InputTag = TAG_NGFireInput;
				Grant.Level = 1;
				const FGameplayAbilitySpecHandle Handle = Grant.Give(ASC, ServerState.Pawn);
				ASSERT_THAT(IsTrue(Handle.IsValid()));
			})
			.UntilClient(0, [this](FNetworkGASState& ClientState)
			{
				APlayerController* LocalPC = ClientState.World->GetFirstPlayerController();
				if (!LocalPC)
				{
					return false;
				}
				auto* PS = LocalPC->GetPlayerState<ANextgenonePlayerState>();
				auto* Pawn = Cast<ANextgenoneCharacter>(LocalPC->GetPawn());
				auto* ASC = PS ? Cast<UNGPlayerAbilitySystemComponent>(PS->GetAbilitySystemComponent()) : nullptr;
				if (!PS || !Pawn || !ASC || ASC->GetAvatarActor() != Pawn)
				{
					return false;
				}
				for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
				{
					if (Spec.GetDynamicSpecSourceTags().HasTagExact(TAG_NGFireInput))
					{
						ClientState.PlayerState = PS;
						ClientState.Pawn = Pawn;
						ClientState.bAbilitiesReplicated = true;
						return true;
					}
				}
				return false;
			})
			.ThenClient(0, [this](FNetworkGASState& ClientState)
			{
				ASSERT_THAT(IsTrue(ClientState.bAbilitiesReplicated));
				ASSERT_THAT(IsNotNull(ClientState.PlayerState));
				ASSERT_THAT(IsNotNull(ClientState.Pawn));
			});
	}

	TEST_METHOD(ServerRespawn_RebindsClientPlayerStateASC_ToNewPawnWithFreshVitals)
	{
		Network
			.UntilServer([this](FNetworkGASState& ServerState)
			{
				for (FConstPlayerControllerIterator It = ServerState.World->GetPlayerControllerIterator(); It; ++It)
				{
					APlayerController* PC = It->Get();
					if (PC && PC->GetPawn())
					{
						ServerState.PlayerState = PC->GetPlayerState<ANextgenonePlayerState>();
						ServerState.InitialPawn = Cast<ANextgenoneCharacter>(PC->GetPawn());
						break;
					}
				}
				return ServerState.PlayerState != nullptr && ServerState.InitialPawn != nullptr;
			})
			.UntilClient(0, [this](FNetworkGASState& ClientState)
			{
				APlayerController* LocalPC = ClientState.World->GetFirstPlayerController();
				auto* PS = LocalPC ? LocalPC->GetPlayerState<ANextgenonePlayerState>() : nullptr;
				auto* Pawn = LocalPC ? Cast<ANextgenoneCharacter>(LocalPC->GetPawn()) : nullptr;
				auto* ASC = PS ? Cast<UNGPlayerAbilitySystemComponent>(PS->GetAbilitySystemComponent()) : nullptr;
				if (!PS || !Pawn || !ASC || ASC->GetAvatarActor() != Pawn)
				{
					return false;
				}
				ClientState.InitialPawn = Pawn;
				return true;
			})
			.ThenServer([this](FNetworkGASState& ServerState)
			{
				auto* ASC = Cast<UNGPlayerAbilitySystemComponent>(ServerState.PlayerState->GetAbilitySystemComponent());
				ASSERT_THAT(IsNotNull(ASC));
				ServerState.InitialGeneration = ASC->GetAvatarGeneration();

				APlayerController* PC = ServerState.InitialPawn->GetController<APlayerController>();
				ASSERT_THAT(IsNotNull(PC));
				PC->UnPossess();
				ServerState.World->GetAuthGameMode()->RestartPlayer(PC);

				ServerState.Pawn = Cast<ANextgenoneCharacter>(PC->GetPawn());
				ASSERT_THAT(IsNotNull(ServerState.Pawn));
				ASSERT_THAT(AreNotEqual(ServerState.InitialPawn, ServerState.Pawn));
				ASSERT_THAT(AreEqual(static_cast<AActor*>(ServerState.Pawn), ASC->GetAvatarActor()));
				ASSERT_THAT(AreEqual(ServerState.InitialGeneration + 1u, ASC->GetAvatarGeneration()));
			})
			.UntilClient(0, [this](FNetworkGASState& ClientState)
			{
				APlayerController* LocalPC = ClientState.World->GetFirstPlayerController();
				auto* PS = LocalPC ? LocalPC->GetPlayerState<ANextgenonePlayerState>() : nullptr;
				auto* NewPawn = LocalPC ? Cast<ANextgenoneCharacter>(LocalPC->GetPawn()) : nullptr;
				auto* ASC = PS ? Cast<UNGPlayerAbilitySystemComponent>(PS->GetAbilitySystemComponent()) : nullptr;
				if (!PS || !NewPawn || NewPawn == ClientState.InitialPawn || !ASC || ASC->GetAvatarActor() != NewPawn)
				{
					return false;
				}
				ClientState.PlayerState = PS;
				ClientState.Pawn = NewPawn;
				return true;
			})
			.ThenClient(0, [this](FNetworkGASState& ClientState)
			{
				ASSERT_THAT(IsNotNull(ClientState.Pawn));
				ASSERT_THAT(AreNotEqual(ClientState.InitialPawn, ClientState.Pawn));
				ASSERT_THAT(IsNear(ClientState.Pawn->GetMaxHealth(), ClientState.Pawn->GetHealth(), KINDA_SMALL_NUMBER));
				ASSERT_THAT(IsNear(ClientState.Pawn->GetMaxShield(), ClientState.Pawn->GetShield(), KINDA_SMALL_NUMBER));
			});
	}
};

#endif // ENABLE_PIE_NETWORK_TEST
