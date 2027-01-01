#include "Gameplay/AI/NGBotCharacter.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Gameplay/Teams/NGTeamComponent.h"
#include "GameplayTags/NGGameplayTags.h"

namespace
{
	bool IsLivingFriendlyPawn(const UNGTeamComponent* BotTeam, const APawn* Candidate)
	{
		if (!IsValid(Candidate) || !BotTeam || BotTeam->GetAttitudeTowards(Candidate) != ETeamAttitude::Friendly)
			return false;
		const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Candidate);
		return !ASC || (ASC->GetAvatarActor() == Candidate && !ASC->HasMatchingGameplayTag(TAG_NGDead));
	}
}

void ANGBotCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && !bHasPatrolAnchor && PatrolRadius > 0.f)
	{
		PatrolAnchor = GetActorLocation();
		bHasPatrolAnchor = true;
	}
}

void ANGBotCharacter::PossessedBy(AController* NewController)
{
	if (NewController && !NewController->IsPlayerController())
	{
		auto* Team = UNGTeamComponent::Find(NewController->GetPlayerState<APlayerState>());
		if (Team && Team->GetTeamName().IsNone())
			Team->SetTeamName(InitialTeamName);
	}
	Super::PossessedBy(NewController);
}

APawn* ANGBotCharacter::ResolveEscortLeader() const
{
	const auto* BotTeam = UNGTeamComponent::Find(this);
	if (!BotTeam) return nullptr;

	if (APawn* ExplicitLeader = EscortLeader.Get(); ExplicitLeader && ExplicitLeader != this && IsLivingFriendlyPawn(BotTeam, ExplicitLeader))
		return ExplicitLeader;

	const UWorld* World = GetWorld();
	if (!World) return nullptr;

	APawn* BestLeader = nullptr;
	double BestDistSq = MAX_dbl;
	const FVector MyLocation = GetActorLocation();
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
		if (!PlayerPawn || PlayerPawn == this || !IsLivingFriendlyPawn(BotTeam, PlayerPawn)) continue;
		const double DistSq = FVector::DistSquared(MyLocation, PlayerPawn->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestLeader = PlayerPawn;
		}
	}
	return BestLeader;
}
