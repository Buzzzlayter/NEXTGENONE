#include "Gameplay/Character/NextgenoneCharacter.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Character/NGFootstepFeedbackComponent.h"
#include "Gameplay/Character/NGRobotPowerComponent.h"
#include "Gameplay/Player/NextgenonePlayerState.h"
#include "AbilitySystem/NGAbilitySystem.h"
#include "Character/NGCharacterVitalsDefinition.h"
#include "Gameplay/Player/NGPlayerContext.h"
#include "Gameplay/Combat/NGCombat.h"
#include "Gameplay/Equipment/NGEquipmentComponent.h"
#include "Gameplay/Equipment/NGEquipmentVisualActor.h"
#include "Gameplay/Character/NGCharacterMovementComponent.h"
#include "Gameplay/Equipment/NGEquipmentInstance.h"
#include "Gameplay/Equipment/NGJetpackDefinition.h"
#include "Gameplay/Interaction/NGInteraction.h"
#include "Gameplay/Combat/NGAimComponent.h"
#include "Gameplay/Character/NGHitReactionComponent.h"
#include "Gameplay/Abilities/NGALSActionAbilities.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Map/UIMarkerComponent.h"


ANextgenoneCharacter::ANextgenoneCharacter(const FObjectInitializer& Init) : Super(Init.SetDefaultSubobjectClass<UNGCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	bReplicates = true;
	Equipment = CreateDefaultSubobject<UNGEquipmentComponent>(TEXT("Equipment"));
	Combat = CreateDefaultSubobject<UNGCombatComponent>(TEXT("Combat"));
	Interaction = CreateDefaultSubobject<UNGInteractionComponent>(TEXT("Interaction"));
	Aim = CreateDefaultSubobject<UNGAimComponent>(TEXT("Aim"));
	HitReaction = CreateDefaultSubobject<UNGHitReactionComponent>(TEXT("HitReaction"));
	GameplayInput = CreateDefaultSubobject<UNGCharacterInputComponent>(TEXT("GameplayInput"));
	CharacterStateMachine = CreateDefaultSubobject<UNGCharacterStateMachineComponent>(TEXT("CharacterStateMachine"));
	Building = CreateDefaultSubobject<UNGBuildComponent>(TEXT("Building"));
	FootstepFeedback = CreateDefaultSubobject<UNGFootstepFeedbackComponent>(TEXT("FootstepFeedback"));
	RobotPower = CreateDefaultSubobject<UNGRobotPowerComponent>(TEXT("RobotPower"));
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}
UAbilitySystemComponent* ANextgenoneCharacter::GetAbilitySystemComponent() const
{
	UAbilitySystemComponent* ASC = BoundASC.Get();
	return ASC && ASC->GetAvatarActor() == this ? ASC : nullptr;
}
bool ANextgenoneCharacter::IsDead() const
{
	return CharacterStateMachine && CharacterStateMachine->HasStateTag(TAG_NGDead);
}
float ANextgenoneCharacter::GetHealth() const
{
	const auto* ASC = GetAbilitySystemComponent();
	return !IsDead() && ASC ? ASC->GetNumericAttribute(UNGHealthSet::GetHealthAttribute()) : 0.f;
}
float ANextgenoneCharacter::GetMaxHealth() const
{
	const auto* ASC = GetAbilitySystemComponent();
	return ASC ? ASC->GetNumericAttribute(UNGHealthSet::GetMaxHealthAttribute()) : 0.f;
}
float ANextgenoneCharacter::GetShield() const
{
	const auto* ASC = GetAbilitySystemComponent();
	return !IsDead() && ASC ? ASC->GetNumericAttribute(UNGHealthSet::GetShieldAttribute()) : 0.f;
}
float ANextgenoneCharacter::GetMaxShield() const
{
	const auto* ASC = GetAbilitySystemComponent();
	return ASC ? ASC->GetNumericAttribute(UNGHealthSet::GetMaxShieldAttribute()) : 0.f;
}
float ANextgenoneCharacter::GetShieldSegmentPercent(int32 SegmentIndex, int32 SegmentCount) const
{
	const float MaxShield = GetMaxShield();
	if (SegmentIndex < 0 || SegmentIndex >= SegmentCount || MaxShield <= 0.f) return 0.f;
	return FMath::Clamp(GetShield() / MaxShield * SegmentCount - SegmentIndex, 0.f, 1.f);
}
bool ANextgenoneCharacter::CanInitializeGameplay() const
{
	return !IsActorBeingDestroyed() && !IsDead() && !CharacterStateMachine->HasResourceFailure();
}

void ANextgenoneCharacter::InitializeLifeAttributes(UAbilitySystemComponent& ASC) const
{
	const FGameplayEffectSpecHandle HealthSpec = ASC.MakeOutgoingSpec(
		UNGInitHealthEffect::StaticClass(), 1.f, ASC.MakeEffectContext());
	if (!HealthSpec.IsValid()) return;

	const auto* DefaultVitals = GetDefault<UNGCharacterVitalsDefinition>();
	float StartingHealth = DefaultVitals->MaxHealth;
	float StartingShield = DefaultVitals->MaxShield;
	if (StartingVitals)
	{
		if (FMath::IsFinite(StartingVitals->MaxHealth)) StartingHealth = FMath::Max(1.f, StartingVitals->MaxHealth);
		if (FMath::IsFinite(StartingVitals->MaxShield)) StartingShield = FMath::Max(0.f, StartingVitals->MaxShield);
	}
	else
	{
		for (const UClass* CharacterClass = GetClass(); GConfig && CharacterClass; CharacterClass = CharacterClass->GetSuperClass())
		{
			float ConfiguredHealth = 0.f;
			if (GConfig->GetFloat(TEXT("NEXTGENONE.CharacterHealth"), *CharacterClass->GetPathName(), ConfiguredHealth, GGameIni)
				&& FMath::IsFinite(ConfiguredHealth) && ConfiguredHealth >= 1.f)
			{
				StartingHealth = ConfiguredHealth;
				break;
			}
		}
	}
	HealthSpec.Data->SetSetByCallerMagnitude(UNGInitHealthEffect::InitialHealthMagnitude, StartingHealth);
	HealthSpec.Data->SetSetByCallerMagnitude(UNGInitHealthEffect::InitialShieldMagnitude, StartingShield);
	ASC.ApplyGameplayEffectSpecToSelf(*HealthSpec.Data);
}

bool ANextgenoneCharacter::CanReleaseGameplay() const
{
	return CharacterStateMachine->CanReleaseAvatar();
}

void ANextgenoneCharacter::TryInitializeGameplay()
{
	ANextgenonePlayerState* PS = GetPlayerState<ANextgenonePlayerState>();
	if (!PS || !CanInitializeGameplay() || (PS->GetPawn() && PS->GetPawn() != this)) return;
	auto* ASC = PS->GetAbilitySystemComponent();
	// A delayed OnRep from an old Pawn must not steal a newer avatar.
	if (!HasAuthority() && ASC->GetAvatarActor() && ASC->GetAvatarActor() != PS && ASC->GetAvatarActor() != this)
	{
		const auto* Old = Cast<INGAbilitySystemAvatar>(ASC->GetAvatarActor());
		if (PS->GetPawn() != this && (!Old || Old->CanInitializeGameplay())) return;
	}
	if (BoundASC == ASC && ASC->GetAvatarActor() == this)
	{
		ASC->RefreshAbilityActorInfo();
		CharacterStateMachine->NotifyGameplayReady(ASC);
		RefreshEquipment();
		return;
	}
	if (BoundASC.IsValid()) UnbindGameplay();
	if (HasAuthority()) { if (!PS->StartLife(this)) return; }
	else ASC->InitAbilityActorInfo(PS, this);
	BoundASC = ASC;
	Equipment->BindContext(ASC, PS->Inventory, GetMesh());
	Combat->BindAbilitySystem(ASC);
	Interaction->BindAbilitySystem(ASC);
	PS->Inventory->GrantStarterInventory();
	Combat->BindInventory(PS->Inventory);
	Building->BindInventory(PS->Inventory);
	HealthHandle = ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetHealthAttribute()).AddUObject(this, &ThisClass::HealthChanged);
	MaxHealthHandle = ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::HealthChanged);
	ShieldHandle = ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetShieldAttribute()).AddUObject(this, &ThisClass::ShieldChanged);
	MaxShieldHandle = ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetMaxShieldAttribute()).AddUObject(this, &ThisClass::ShieldChanged);
	RagdollTagHandle = ASC->RegisterGameplayTagEvent(TAG_NGRagdollActive, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::RagdollTagChanged);
	RagdollTagChanged(TAG_NGRagdollActive, ASC->GetTagCount(TAG_NGRagdollActive));
	// Startup effects run before delegate binding; observe their final health, including a lethal result.
	FOnAttributeChangeData InitialVitals;
	HealthChanged(InitialVitals);
	ShieldChanged(InitialVitals);
	CharacterStateMachine->NotifyGameplayReady(ASC);
	RefreshEquipment();

	UE_LOG(LogTemp, Display, TEXT("NG_ASC_READY authority=%d pawn=%s owner=%s avatar=%s"), HasAuthority(), *GetName(), *GetNameSafe(ASC->GetOwnerActor()), *GetNameSafe(ASC->GetAvatarActor()));
}
void ANextgenoneCharacter::UnbindGameplay()
{
	auto* ASC = BoundASC.Get();
	if (!ASC) return;
	auto* PS = Cast<ANextgenonePlayerState>(ASC->GetOwnerActor());
	if (HasAuthority() && PS && ASC->GetAvatarActor() == this)
	{
		PS->ReleaseAvatar(this);
		return;
	}
	ReleaseGameplayResources();
	if (ASC && ASC->GetAvatarActor() == this)
	{
		if (auto* GameplayASC = Cast<UNGAbilitySystemComponent>(ASC)) GameplayASC->ClearAbilityInput();
		ASC->CancelAllAbilities();
		if (ASC->GetAvatarActor() == this) ASC->SetAvatarActor(nullptr);
	}
}

void ANextgenoneCharacter::ReleaseGameplayResources()
{
	auto* ASC = BoundASC.Get();
	BoundASC.Reset();
	if (ASC)
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetHealthAttribute()).Remove(HealthHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetMaxHealthAttribute()).Remove(MaxHealthHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetShieldAttribute()).Remove(ShieldHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(UNGHealthSet::GetMaxShieldAttribute()).Remove(MaxShieldHandle);
		ASC->RegisterGameplayTagEvent(TAG_NGRagdollActive, EGameplayTagEventType::NewOrRemoved).Remove(RagdollTagHandle);
	}
	HealthHandle.Reset(); MaxHealthHandle.Reset(); RagdollTagHandle.Reset();
	ShieldHandle.Reset(); MaxShieldHandle.Reset();
	GameplayInput->ShutdownInput();
	Equipment->BindContext(nullptr, nullptr, nullptr);
	CharacterStateMachine->SuspendResources();
	Combat->BindInventory(nullptr);
	Building->BindInventory(nullptr);
	Combat->BindAbilitySystem(nullptr);
	Interaction->BindAbilitySystem(nullptr);
	if (auto* Movement = Cast<UNGCharacterMovementComponent>(GetCharacterMovement())) Movement->SetJetpackContext({}, 0);
}

void ANextgenoneCharacter::GameplayResourcesReady(AActor* Avatar)
{
	if (Avatar != this) return;
	RefreshEquipment();
	if (!HasAuthority() || !CanReleaseGameplay()) return;
	const auto* ASC = BoundASC.Get();
	auto* PS = ASC ? Cast<ANextgenonePlayerState>(ASC->GetOwnerActor()) : nullptr;
	if (!PS || ASC->GetAvatarActor() != this) return;
	if (!GetController()) PS->ReleaseAvatar(this);
	else PS->ResumePendingLife(this);
}

void ANextgenoneCharacter::RefreshEquipment()
{
	auto* ASC = GetAbilitySystemComponent();
	auto* PS = GetPlayerState<ANextgenonePlayerState>();
	const bool bPresentationAllowed = !IsDead() && !CharacterStateMachine->HasResourceFailure();
	const bool bGameplayReady = bPresentationAllowed && ASC && PS
		&& NGPlayerContext::GetCurrentASC(this, false)
		&& CharacterStateMachine->IsGameplayReady(TAG_NGAlive);
	if (!bGameplayReady) Equipment->Shutdown();
	// Proxy appearance does not wait for owner-only inventory/spec replication.
	Equipment->BindContext(ASC, PS ? PS->Inventory.Get() : nullptr, bPresentationAllowed ? GetMesh() : nullptr);
	if (bGameplayReady) Equipment->ActivateEquipment();
}
void ANextgenoneCharacter::UpdateJetpackContext()
{
	auto* Movement = Cast<UNGCharacterMovementComponent>(GetCharacterMovement());
	if (!Movement) return;
	const auto* Source = Equipment->FindInstance(TAG_NGSlotEquipmentBack);
	const auto* Definition = Source ? Cast<UNGJetpackDefinition>(Source->GetDefinition()) : nullptr;
	if (Definition && Definition->Movement.IsValid() && !IsDead() && !CharacterStateMachine->HasResourceFailure()
		&& GetAbilitySystemComponent() && Source->GetAvatar() == this
		&& (GetLocalRole() == ROLE_SimulatedProxy || Equipment->IsCurrent(Source)))
		Movement->SetJetpackContext(Definition->Movement, Source->GetGeneration());
	else Movement->SetJetpackContext({}, 0);
}
bool ANextgenoneCharacter::IsAimCameraActive() const
{
	const auto* ASC = GetAbilitySystemComponent();
	return IsLocallyControlled() && !IsDead() && ASC && ASC->HasMatchingGameplayTag(TAG_NGWeaponAiming);
}

bool ANextgenoneCharacter::IsPoweredFlightActive() const
{
	const auto* Movement = Cast<UNGCharacterMovementComponent>(GetCharacterMovement());
	return Movement && Movement->GetPresentationMovementMode() == MOVE_Falling && Movement->IsJetpackThrustActive();
}

void ANextgenoneCharacter::ApplyCombatPresentation()
{
	const auto WeaponState = Combat->GetEquipment();
	const auto* Def = WeaponState.Definition.Get();
	const bool bBuilding = !IsDead() && Building->IsBuilding();
	const bool bArmed = !bBuilding && !IsDead() && !CharacterStateMachine->HasResourceFailure() && WeaponState.bEquipped && Def;
	const auto DesiredOverlay = bBuilding ? EALSOverlayState::Box : (bArmed ? Def->Overlay : EALSOverlayState::Masculine);
	if (GetOverlayState() != DesiredOverlay)
	{
		SetOverlayState(DesiredOverlay);
	}
	Super::AimAction_Implementation(bArmed && Combat->IsAiming());
	if (auto* Visual = Equipment->GetVisualActor(TAG_NGSlotEquipmentWeapon))
		Visual->SetActorHiddenInGame(!bArmed || GetMovementState() == EALSMovementState::Mantling || GetMovementState() == EALSMovementState::Ragdoll);
}
void ANextgenoneCharacter::OnGaitChanged(EALSGait PreviousGait)
{
	Super::OnGaitChanged(PreviousGait);
	if (HasAuthority() && GetGait() == EALSGait::Sprinting)
		if (auto* ASC = GetAbilitySystemComponent())
		{
			FGameplayTagContainer ItemActions; ItemActions.AddTag(TAG_NGItemActivateAbility);
			ASC->CancelAbilities(&ItemActions);
		}
}

void ANextgenoneCharacter::OnOverlayStateChanged(EALSOverlayState PreviousState)
{
	Super::OnOverlayStateChanged(PreviousState);
	if (Combat->GetEquipment().bEquipped) ApplyCombatPresentation();
}
void ANextgenoneCharacter::Tick(float DeltaSeconds)
{
	if (IsDead())
	{
		// Death ragdolls are cosmetic local physics. Retain the engine/Blueprint actor tick
		// without following the server's live-ragdoll pelvis target.
		ACharacter::Tick(DeltaSeconds);
		return;
	}
	Super::Tick(DeltaSeconds);
}
void ANextgenoneCharacter::RagdollStart()
{
	if (IsDead() && HitReaction && HitReaction->StartAlternateDeathRagdoll(GetMesh(), GetVelocity()))
	{
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetCharacterMovement()->DisableMovement();
		GetCharacterMovement()->SetComponentTickEnabled(false);
		SetMovementState(EALSMovementState::Ragdoll);
		return;
	}
	if (GetMovementState() != EALSMovementState::Ragdoll) Super::RagdollStart();
	if (IsDead())
	{
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GetMesh()->bOnlyAllowAutonomousTickPose = false;
		// Cosmetic ragdolls differ on each machine and cannot be authoritative movement obstacles.
		GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		GetMesh()->CanCharacterStepUpOn = ECB_No;
		GetCharacterMovement()->NetworkSmoothingMode = ENetworkSmoothingMode::Disabled;
		GetCharacterMovement()->SetComponentTickEnabled(false);
		// The permanent cosmetic corpse is independent of capsule/possession movement.
		GetMesh()->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		if (HitReaction) HitReaction->ReleaseToRagdoll();
	}
}

bool ANextgenoneCharacter::CanAcceptClientLocomotion() const
{
	const auto* ASC = GetAbilitySystemComponent();
	return Super::CanAcceptClientLocomotion() && ASC && !CharacterStateMachine->HasResourceFailure() && !IsDead() && GetHealth() > 0.f
		&& !ASC->HasMatchingGameplayTag(TAG_NGDead) && !ASC->HasMatchingGameplayTag(TAG_NGDashActive)
		&& !ASC->HasMatchingGameplayTag(TAG_NGMantleActive)
		&& !ASC->HasMatchingGameplayTag(TAG_NGRollActive) && !ASC->HasMatchingGameplayTag(TAG_NGRagdollActive);
}

void ANextgenoneCharacter::RequestALSAbility(FGameplayTag InputTag)
{
	if (IsDead() || (!HasAuthority() && !IsLocallyControlled())) return;
	if (auto* ASC = Cast<UNGAbilitySystemComponent>(GetAbilitySystemComponent())) ASC->TryActivateAbilityByInputTag(InputTag);
}

void ANextgenoneCharacter::Replicated_PlayMontage_Implementation(UAnimMontage* Montage, float PlayRate)
{
	// Legacy ALS roll/breakfall entry point is intent only. Ignore the supplied asset and rate.
	RequestALSAbility(TAG_NGInputRoll);
}

void ANextgenoneCharacter::ReplicatedRagdollStart()
{
	if (GetMovementState() != EALSMovementState::Ragdoll) RequestALSAbility(TAG_NGInputRagdoll);
}

void ANextgenoneCharacter::ReplicatedRagdollEnd()
{
	if (!HasAuthority() || IsDead() || GetHealth() <= 0.f) return;
	if (auto* ASC = GetAbilitySystemComponent(); UNGRagdollAbility::CanRequestGetUp(ASC))
	{
		FGameplayTagContainer AbilityTagsToCancel;
		AbilityTagsToCancel.AddTag(TAG_NGRagdollAbility);
		ASC->CancelAbilities(&AbilityTagsToCancel);
	}
}

void ANextgenoneCharacter::RagdollTagChanged(FGameplayTag Tag, int32 Count)
{
	const auto* ASC = GetAbilitySystemComponent();
	if (!ASC || IsDead()) return;
	if (Count > 0) RagdollStart();
	else if (HasAuthority() && GetMovementState() == EALSMovementState::Ragdoll && GetHealth() > 0.f)
		Super::ReplicatedRagdollEnd();
}
void ANextgenoneCharacter::RagdollEnd()
{
	// Includes late ALS multicast/get-up requests arriving after death.
	if (!IsDead())
	{
		Super::RagdollEnd();
		ApplyCombatPresentation();
	}
}
void ANextgenoneCharacter::HealthChanged(const FOnAttributeChangeData& Data)
{
	auto* ASC = BoundASC.Get();
	if (!ASC || ASC->GetAvatarActor() != this || IsDead()) return;
	if (HasAuthority() && GetHealth() <= 0.f)
	{
		Equipment->Shutdown();
		ASC->CancelAllAbilities();
		CharacterStateMachine->NotifyDeath();
	}
	OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
}
void ANextgenoneCharacter::ShieldChanged(const FOnAttributeChangeData&)
{
	if (GetAbilitySystemComponent()) OnShieldChanged.Broadcast(GetShield(), GetMaxShield());
}
void ANextgenoneCharacter::StateChanged(FGameplayTag Previous, FGameplayTag Current)
{
	const bool bNowDead = IsDead();
	RefreshEquipment();
	if (bNowDead)
	{
		TInlineComponentArray<UUIMarkerComponent*> CharacterMarkers(this);
		for (UUIMarkerComponent* Marker : CharacterMarkers)
			Marker->DestroyComponent();

		// Death collision is gameplay state, independent of the cosmetic ragdoll cue.
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GameplayInput->ShutdownInput();
		GetCharacterMovement()->DisableMovement();
	}
	if (Previous.MatchesTag(TAG_NGDead) != bNowDead) OnDeathChanged.Broadcast(bNowDead);
	OnHealthChanged.Broadcast(GetHealth(), GetMaxHealth());
	OnShieldChanged.Broadcast(GetShield(), GetMaxShield());
}
void ANextgenoneCharacter::StateResourcesFailed()
{
	GameplayInput->ShutdownInput();
	GetCharacterMovement()->DisableMovement();
	Interaction->EndInteraction();
	Equipment->Shutdown();
}
void ANextgenoneCharacter::PossessedBy(AController* C) { Super::PossessedBy(C); TryInitializeGameplay(); }
void ANextgenoneCharacter::UnPossessed()
{
	GameplayInput->ShutdownInput();
	Equipment->Shutdown();
	if (!HasAuthority() || CharacterStateMachine->CanReleaseAvatar()) UnbindGameplay();
	Super::UnPossessed();
	CharacterStateMachine->RefreshResources();
}
void ANextgenoneCharacter::OnRep_PlayerState() { Super::OnRep_PlayerState(); TryInitializeGameplay(); }
void ANextgenoneCharacter::OnRep_Controller() { Super::OnRep_Controller(); if (!IsLocallyControlled()) GameplayInput->ShutdownInput(); TryInitializeGameplay(); CharacterStateMachine->RefreshResources(); }
void ANextgenoneCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	Equipment->OnContextChanged.AddUObject(this, &ThisClass::UpdateJetpackContext);
	CharacterStateMachine->OnResourcesReady.AddUObject(this, &ThisClass::GameplayResourcesReady);
	UpdateJetpackContext();
}
void ANextgenoneCharacter::BeginPlay()
{
	Combat->OnPresentationChanged.AddUObject(this, &ThisClass::ApplyCombatPresentation);
	Equipment->BindContext(nullptr, nullptr, GetMesh());
	CharacterStateMachine->OnStateChanged.AddUObject(this, &ThisClass::StateChanged);
	CharacterStateMachine->OnResourceFailure.AddUObject(this, &ThisClass::StateResourcesFailed);
	Super::BeginPlay();
	if (CharacterStateMachine->HasResourceFailure()) StateResourcesFailed();
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	TryInitializeGameplay();
	if (auto* ASC = BoundASC.Get(); ASC && ASC->GetAvatarActor() == this) CharacterStateMachine->NotifyGameplayReady(ASC);
	CharacterStateMachine->RestorePresentation();
	ApplyCombatPresentation();
}
void ANextgenoneCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	Equipment->OnContextChanged.RemoveAll(this);
	Combat->OnPresentationChanged.RemoveAll(this);
	CharacterStateMachine->OnResourcesReady.RemoveAll(this);
	CharacterStateMachine->OnResourceFailure.RemoveAll(this);
	CharacterStateMachine->OnStateChanged.RemoveAll(this);
	auto* ASC = BoundASC.Get();
	auto* PS = ASC ? Cast<ANextgenonePlayerState>(ASC->GetOwnerActor()) : nullptr;
	ReleaseGameplayResources();
	if (HasAuthority() && IsValid(PS)) PS->ReleaseAvatar(this);
	Super::EndPlay(Reason);
	if (HasAuthority() && IsValid(PS) && Reason == EEndPlayReason::Destroyed) PS->ResumePendingLife(this);
}

void ANextgenoneCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (!IsDead() && !CharacterStateMachine->HasResourceFailure()) GameplayInput->InitializeInput(PlayerInputComponent);
	else GameplayInput->ShutdownInput();
	CharacterStateMachine->RefreshResources();
}
