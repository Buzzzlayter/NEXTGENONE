#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildTags.h"
#include "Gameplay/Character/NextgenoneCharacter.h"

#include "Input/PlayerInputSubsystem.h"
#include "NGGameUserSettings.h"
#include "AbilitySystem/NGAbilitySystem.h"
#include "Character/ALSBaseCharacter.h"
#include "Character/ALSPlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildCamera, "Input.Build.Camera");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildClockwise, "Input.Build.Clockwise");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildLower, "Input.Build.Lower");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildModifier, "Input.Build.Modifier");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildNextCandidate, "Input.Build.NextCandidate");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildPreviousCandidate, "Input.Build.PreviousCandidate");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildRaise, "Input.Build.Raise");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildReverse, "Input.Build.Reverse");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildSnap, "Input.Build.Snap");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildStep, "Input.Build.Step");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildWheel, "Input.Build.Wheel");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildDemolish, "Input.Build.Demolish");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildNextBlueprint, "Input.Build.NextBlueprint");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(BuildUndo, "Input.Build.Undo");

	ENGBuildCamera GetCameraPreset(const AALSBaseCharacter& Pawn)
	{
		if (Pawn.GetViewMode() == EALSViewMode::FirstPerson) return ENGBuildCamera::FirstPerson;
		return Pawn.IsRightShoulder() ? ENGBuildCamera::RightShoulder : ENGBuildCamera::LeftShoulder;
	}

	void ApplyCameraPreset(AALSBaseCharacter& Pawn, ENGBuildCamera Preset)
	{
		if (Preset == ENGBuildCamera::KeepCurrent) return;
		if (Preset != ENGBuildCamera::FirstPerson) Pawn.SetRightShoulder(Preset == ENGBuildCamera::RightShoulder);
		Pawn.SetViewMode(Preset == ENGBuildCamera::FirstPerson ? EALSViewMode::FirstPerson : EALSViewMode::ThirdPerson);
	}
}

void UNGCharacterInputComponent::BindInputPolicy()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	UPlayerInputSubsystem* Input = PC && PC->GetLocalPlayer() ? PC->GetLocalPlayer()->GetSubsystem<UPlayerInputSubsystem>() : nullptr;
	if (!Input) return;
	LocalInput = Input;
	if (const auto* Character = Cast<ANextgenoneCharacter>(Pawn))
	{
		Character->Building->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::BuildStateChanged);
		BuildStateChanged();
	}
	Input->OnGameplayInputBlockedChanged.AddUniqueDynamic(this, &ThisClass::GameplayBlocked);
	GameplayBlocked(Input->IsGameplayInputBlocked());
}

void UNGCharacterInputComponent::UnbindInputPolicy()
{
	if (const auto* Character = Cast<ANextgenoneCharacter>(GetOwner()))
		Character->Building->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::BuildStateChanged);
	RestoreCamera();
	CancelPendingDash();
	CancelBuildPlacement();
	if (UPlayerInputSubsystem* Input = LocalInput.Get())
	{
		Input->OnGameplayInputBlockedChanged.RemoveDynamic(this, &ThisClass::GameplayBlocked);
	}
	LocalInput.Reset();
}

void UNGCharacterInputComponent::BuildStateChanged()
{
	auto* Character = Cast<ANextgenoneCharacter>(GetOwner());
	if (!Character || !Character->IsLocallyControlled() || !Character->Building->IsBuilding())
	{
		CancelBuildPlacement();
		RestoreCamera();
		WheelRemainder = 0.f;
		return;
	}
	if (!SavedCamera.IsSet())
	{
		SavedCamera = GetCameraPreset(*Character);
		bSavedRightShoulder = Character->IsRightShoulder();
		if (PreferredBuildCamera.IsSet()) ApplyCameraPreset(*Character, PreferredBuildCamera.GetValue());
	}
	const auto* Block = Character->Building->GetSelectedBlueprint();
	const auto Preset = Block ? Block->CameraPreset : ENGBuildCamera::KeepCurrent;
	if (LastForcedCamera.IsSet() && LastForcedCamera.GetValue() == Preset) return;
	LastForcedCamera = Preset;
	ApplyCameraPreset(*Character, Preset);
}

void UNGCharacterInputComponent::RestoreCamera()
{
	if (!SavedCamera.IsSet()) return;
	if (auto* Character = Cast<ANextgenoneCharacter>(GetOwner()); Character && Character->IsLocallyControlled())
	{
		Character->SetRightShoulder(bSavedRightShoulder);
		ApplyCameraPreset(*Character, SavedCamera.GetValue());
	}
	SavedCamera.Reset();
	LastForcedCamera.Reset();
}

void UNGCharacterInputComponent::CycleBuildCamera()
{
	auto* Character = Cast<ANextgenoneCharacter>(GetOwner());
	if (!Character || !Character->Building->IsBuilding()) return;
	switch (GetCameraPreset(*Character))
	{
	case ENGBuildCamera::RightShoulder: PreferredBuildCamera = ENGBuildCamera::LeftShoulder; break;
	case ENGBuildCamera::LeftShoulder: PreferredBuildCamera = ENGBuildCamera::FirstPerson; break;
	default: PreferredBuildCamera = ENGBuildCamera::RightShoulder; break;
	}
	ApplyCameraPreset(*Character, PreferredBuildCamera.GetValue());
}

void UNGCharacterInputComponent::GameplayBlocked(bool bBlocked)
{
	if (bBlocked)
	{
		CancelPendingDash();
		CancelBuildPlacement();
	}
	SetGameplayInputBlocked(bBlocked);
	if (bBlocked)
		if (UNGAbilitySystemComponent* ASC = GetInputASC(); ASC && ASC->GetAvatarActor() == GetOwner())
		{
			FGameplayTagContainer Movement; Movement.AddTag(TAG_NGMovementAbility);
			ASC->CancelAbilities(&Movement);
		}
}

void UNGCharacterInputComponent::HandleNativeInput_Implementation(FGameplayTag Tag, const FInputActionValue& Value, ETriggerEvent Phase)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	AALSBaseCharacter* ALS = Cast<AALSBaseCharacter>(Pawn);
	const bool bReleased = Phase == ETriggerEvent::Completed || Phase == ETriggerEvent::Canceled;
	const bool bStarted = Phase == ETriggerEvent::Triggered && !ActivatedNativeActions.Contains(Tag);
	if (Phase == ETriggerEvent::Triggered) ActivatedNativeActions.Add(Tag);
	if (bReleased) ActivatedNativeActions.Remove(Tag);
	if (!Pawn) return;
	if (Tag == TAG_NGBuildInputPlace)
	{
		if (bStarted) StartBuildPlacement();
		else if (bReleased) CancelBuildPlacement();
		return;
	}
	if (Tag == BuildModifier) return;
	if (const auto* Character = Cast<ANextgenoneCharacter>(Pawn); Character && Character->Building->IsBuilding())
	{
		auto* Building = Character->Building.Get();
		if (Tag == BuildWheel)
		{
			if (Phase == ETriggerEvent::Triggered && Value.GetValueType() == EInputActionValueType::Axis1D)
			{
				WheelRemainder += Value.Get<float>();
				const int32 Steps = FMath::TruncToInt(WheelRemainder);
				WheelRemainder -= Steps;
				if (Steps) Building->RotateBlock(FMath::Clamp(Steps, -24, 24));
			}
			return;
		}
		if (bStarted)
		{
			if (Tag == BuildCamera) { CycleBuildCamera(); return; }
			if (Tag == BuildSnap)
			{
				const APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
				const bool bGamepad = LocalInput.IsValid() && LocalInput->IsGamepad();
				if (!bGamepad && PC && PC->IsInputKeyDown(EKeys::RightMouseButton))
				{
					OnBuildCatalogRequested.Broadcast();
					return;
				}
				Building->ToggleSnapping();
				return;
			}
			if (Tag == BuildStep) { Building->CycleRotationStep(); return; }
			if (Tag == BuildRaise || Tag == BuildLower) { Building->ShiftBlock(Tag == BuildRaise ? 1 : -1); return; }
			if (Tag == BuildNextCandidate || Tag == BuildPreviousCandidate)
			{
				Building->CycleCandidate(Tag == BuildNextCandidate ? 1 : -1);
				return;
			}
			if (Tag == BuildClockwise || Tag == BuildReverse)
			{
				const int32 Direction = Tag == BuildClockwise ? 1 : -1;
				if (ActivatedNativeActions.Contains(BuildModifier)) Building->ShiftBlock(Direction);
				else Building->RotateBlock(Direction);
				return;
			}
		}
	}
	if (Tag == TAG_NGBuildInputCatalog)
	{
		if (bStarted) OnBuildCatalogRequested.Broadcast();
		return;
	}
	if (Tag == TAG_InputMove && Phase != ETriggerEvent::Started)
	{
		if (Value.GetValueType() != EInputActionValueType::Axis2D) return;
		FVector2D Move = Value.Get<FVector2D>();
		if (const auto* Settings = UNGGameUserSettings::Get(); Settings && LocalInput.IsValid() && LocalInput->IsGamepad())
		{
			Move = Settings->FilterMove(Move);
		}
		if (ALS) { ALS->ForwardMovementAction(Move.Y); ALS->RightMovementAction(Move.X); }
		return;
	}
	if (Tag == TAG_InputCameraZoom)
	{
		if (Phase == ETriggerEvent::Triggered && Value.GetValueType() == EInputActionValueType::Axis1D)
		{
			if (const auto* Character = Cast<ANextgenoneCharacter>(Pawn); Character && Character->Building && Character->Building->IsBuilding()) return;
			if (const auto* PC = Cast<APlayerController>(Pawn->GetController()))
			{
				if (auto* CameraManager = Cast<AALSPlayerCameraManager>(PC->PlayerCameraManager))
				{
					CameraManager->AddCameraZoomInput(Value.Get<float>());
				}
			}
		}
		return;
	}
	if ((Tag == TAG_InputLookMouse || Tag == TAG_InputLookStick) && Phase == ETriggerEvent::Triggered)
	{
		if (Value.GetValueType() != EInputActionValueType::Axis2D) return;
		FVector2D Look = Value.Get<FVector2D>();
		const bool bStick = Tag == TAG_InputLookStick;
		if (const auto* Settings = UNGGameUserSettings::Get())
		{
			const auto* ASC = GetInputASC();
			Look = Settings->ScaleLook(Look, bStick, ASC && ASC->HasMatchingGameplayTag(TAG_NGWeaponAiming));
		}
		const float Delta = GetWorld()->GetDeltaSeconds();
		Pawn->AddControllerYawInput(Look.X * (bStick ? StickYawDegreesPerSecond * Delta : 1.f));
		Pawn->AddControllerPitchInput(Look.Y * (bStick ? StickPitchDegreesPerSecond * Delta : 1.f));
		return;
	}
	if (Tag == TAG_InputSprint && ALS && (bStarted || bReleased)) { ALS->SprintAction(bStarted); return; }
	if (bStarted && ALS)
	{
		if (Tag == TAG_InputStance) { ALS->StanceAction(); return; }
		else if (Tag == TAG_InputWalk) { ALS->WalkAction(); return; }
		else if (Tag == TAG_InputCameraTap) { ALS->CameraTapAction(); return; }
		else if (Tag == TAG_InputCameraHeld) { ALS->CameraHeldAction(); return; }
		else if (Tag == TAG_InputVelocity) { ALS->VelocityDirectionAction(); return; }
		else if (Tag == TAG_InputLooking) { ALS->LookingDirectionAction(); return; }
	}
	// Native compatibility: unknown action tags are forwarded without domain-specific routing.
	if (UNGAbilitySystemComponent* ASC = GetInputASC(); ASC && ASC->GetAvatarActor() == Pawn)
	{
		if (bStarted) DispatchAbilityPress(*ASC, Tag);
		else if (bReleased) ASC->AbilityInputTagReleased(Tag);
	}
}

void UNGCharacterInputComponent::DispatchAbilityPress(UNGAbilitySystemComponent& ASC, FGameplayTag Tag)
{
	const auto* Character = Cast<ANextgenoneCharacter>(GetOwner());
	if (Character && Character->Building->IsBuilding())
	{
		if (Tag == TAG_InputPrimary) { StartBuildPlacement(); return; }
		if (Tag == TAG_NGInputAim) { OnBuildCatalogRequested.Broadcast(); return; }
		if (Tag == BuildDemolish)
		{
			if (ActivatedNativeActions.Contains(BuildModifier)) ASC.TryActivateAbilityByInputTag(BuildUndo);
			else Character->Building->ToggleDemolishMode();
			return;
		}
		if (Tag == BuildNextBlueprint && ActivatedNativeActions.Contains(BuildModifier))
		{
			Character->Building->CycleRotationStep();
			return;
		}
	}
	const auto* Settings = UNGGameUserSettings::Get();
	UWorld* World = GetWorld();
	const float Delay = Settings ? FMath::Clamp(Settings->GetDashDirectionRegistrationDelay(), 0.f, .5f) : 0.f;
	if (Tag != TAG_NGInputDash || !World || Delay <= UE_SMALL_NUMBER)
	{
		Super::DispatchAbilityPress(ASC, Tag);
		return;
	}

	FTimerManager& Timers = World->GetTimerManager();
	if (!Timers.TimerExists(DashInputTimer))
	{
		Timers.SetTimer(DashInputTimer, this, &ThisClass::DispatchDash, Delay, false);
	}
}

void UNGCharacterInputComponent::StartBuildPlacement()
{
	const auto* Character = Cast<ANextgenoneCharacter>(GetOwner());
	if (!Character || !Character->Building->IsBuilding() || !CanProcessInput()) return;
	if (Character->Building->IsDemolishMode())
	{
		Character->Building->RequestDemolish();
		return;
	}
	Character->Building->RequestPlace();
	GetWorld()->GetTimerManager().SetTimer(BuildRepeatTimer, this, &ThisClass::RepeatBuildPlacement, .15f, true, .35f);
}

void UNGCharacterInputComponent::RepeatBuildPlacement()
{
	const auto* Character = Cast<ANextgenoneCharacter>(GetOwner());
	auto* ASC = GetInputASC();
	if (!Character || !Character->Building->IsBuilding() || !CanProcessInput()
		|| (!IsAbilityInputHeld(TAG_InputPrimary) && !ActivatedNativeActions.Contains(TAG_NGBuildInputPlace))
		|| !ASC || ASC->GetAvatarActor() != Character)
	{
		CancelBuildPlacement();
		return;
	}
	Character->Building->RequestPlace(true);
}

void UNGCharacterInputComponent::CancelBuildPlacement()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(BuildRepeatTimer);
	if (const auto* Character = Cast<ANextgenoneCharacter>(GetOwner()); Character && Character->Building)
		Character->Building->EndPlacement();
}

void UNGCharacterInputComponent::DispatchDash()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	auto* ASC = GetInputASC();
	if (!CanProcessInput() || !ASC || ASC->GetAvatarActor() != Pawn)
	{
		return;
	}

	ASC->AbilityInputTagPressed(TAG_NGInputDash);
	if (!IsAbilityInputHeld(TAG_NGInputDash) && !ActivatedNativeActions.Contains(TAG_NGInputDash))
	{
		ASC->AbilityInputTagReleased(TAG_NGInputDash);
	}
}

void UNGCharacterInputComponent::CancelPendingDash()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DashInputTimer);
	}
}
