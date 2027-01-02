// Copyright:       Copyright (C) 2022 Doğa Can Yanıkoğlu
// Source Code:     https://github.com/dyanikoglu/ALS-Community


#include "Character/ALSBaseCharacter.h"


#include "Character/Animation/ALSCharacterAnimInstance.h"
#include "Character/Animation/ALSPlayerCameraBehavior.h"
#include "Animation/PoseSnapshot.h"
#include "Library/ALSMathLibrary.h"
#include "Components/ALSDebugComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Character/ALSCharacterMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Math/RotationMatrix.h"


const FName NAME_FP_Camera(TEXT("FP_Camera"));
const FName NAME_Pelvis(TEXT("Pelvis"));
const FName NAME_RagdollPose(TEXT("RagdollPose"));
const FName NAME_RotationAmount(TEXT("RotationAmount"));
const FName NAME_YawOffset(TEXT("YawOffset"));
const FName NAME_root(TEXT("root"));

namespace
{
void ApplyLocomotionMode(AALSBaseCharacter* Character, EMovementMode Mode)
{
	if (Mode == MOVE_Walking || Mode == MOVE_NavWalking)
	{
		Character->SetMovementState(EALSMovementState::Grounded);
	}
	else if (Mode == MOVE_Falling)
	{
		Character->SetMovementState(EALSMovementState::InAir);
	}
}

FVector ProjectDirectionToUp(const FVector& Direction, const FVector& Up)
{
	return FVector::VectorPlaneProject(Direction, Up).GetSafeNormal();
}

void InterpCharacterAroundUp(ACharacter* Character, const FVector& Direction, const FVector& Up, float DeltaTime,
	float InterpSpeed)
{
	FVector CurrentForward = ProjectDirectionToUp(Character->GetActorForwardVector(), Up);
	FVector TargetForward = ProjectDirectionToUp(Direction, Up);
	if (CurrentForward.IsNearlyZero()) CurrentForward = ProjectDirectionToUp(FVector::ForwardVector, Up);
	if (CurrentForward.IsNearlyZero()) CurrentForward = ProjectDirectionToUp(FVector::RightVector, Up);
	if (TargetForward.IsNearlyZero()) TargetForward = CurrentForward;
	const float Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(CurrentForward, TargetForward), Up),
		FVector::DotProduct(CurrentForward, TargetForward));
	const float InterpolatedAngle = FMath::FInterpTo(0.0f, Angle, DeltaTime, InterpSpeed);
	const FVector NewForward = FQuat(Up, InterpolatedAngle).RotateVector(CurrentForward);
	Character->SetActorRotation(FRotationMatrix::MakeFromXZ(NewForward, Up).Rotator());
}
}


AALSBaseCharacter::AALSBaseCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UALSCharacterMovementComponent>(CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = 0;
	bReplicates = true;
	SetReplicatingMovement(true);
}

void AALSBaseCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	MyCharacterMovementComponent = Cast<UALSCharacterMovementComponent>(Super::GetMovementComponent());
}

void AALSBaseCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AALSBaseCharacter, TargetRagdollLocation);
	DOREPLIFETIME_CONDITION(AALSBaseCharacter, ReplicatedCurrentAcceleration, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AALSBaseCharacter, ReplicatedControlRotation, COND_SkipOwner);

	DOREPLIFETIME(AALSBaseCharacter, DesiredGait);
	DOREPLIFETIME_CONDITION(AALSBaseCharacter, DesiredStance, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AALSBaseCharacter, DesiredRotationMode, COND_SkipOwner);

	DOREPLIFETIME_CONDITION(AALSBaseCharacter, RotationMode, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AALSBaseCharacter, OverlayState, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AALSBaseCharacter, ViewMode, COND_SkipOwner);
	DOREPLIFETIME(AALSBaseCharacter, VisibleMesh);
}

void AALSBaseCharacter::OnBreakfall_Implementation()
{
	Replicated_PlayMontage(GetRollAnimation(), 1.35f);
}

void AALSBaseCharacter::Replicated_PlayMontage_Implementation(UAnimMontage* Montage, float PlayRate)
{
	// Legacy presentation helper: no client-selected asset/rate may cross the network.
	if (!HasAuthority() || !IsValid(Montage) || !FMath::IsFinite(PlayRate) || PlayRate <= 0.f) return;
	Multicast_PlayMontage(Montage, PlayRate);
}

void AALSBaseCharacter::BeginPlay()
{
	Super::BeginPlay();

	// If we're in networked game, disable curved movement
	bEnableNetworkOptimizations = !IsNetMode(NM_Standalone);

	// Make sure the mesh and animbp update after the CharacterBP to ensure it gets the most recent values.
	GetMesh()->AddTickPrerequisiteActor(this);

	// Set the Movement Model
	SetMovementModel();

	// Force update states to use the initial desired values.
	ForceUpdateCharacterState();

	if (Stance == EALSStance::Standing)
	{
		UnCrouch();
	}
	else if (Stance == EALSStance::Crouching)
	{
		Crouch();
	}

	// Set default rotation values.
	TargetRotation = GetActorRotation();
	LastVelocityRotation = TargetRotation;
	LastMovementInputRotation = TargetRotation;

	if (GetMesh()->GetAnimInstance() && GetLocalRole() == ROLE_SimulatedProxy)
	{
		GetMesh()->GetAnimInstance()->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}

	MyCharacterMovementComponent->SetMovementSettings(GetTargetMovementSettings());

	ALSDebugComponent = FindComponentByClass<UALSDebugComponent>();
}

void AALSBaseCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Apply the latest validated intents after temporary action gates reopen.
	ProcessPendingClientStateCommands();

	// Set required values
	SetEssentialValues(DeltaTime);


	if (MovementState == EALSMovementState::Grounded)
	{
		UpdateCharacterMovement();
		UpdateGroundedRotation(DeltaTime);
	}
	else if (MovementState == EALSMovementState::InAir)
	{
		UpdateInAirRotation(DeltaTime);
	}
	else if (MovementState == EALSMovementState::Ragdoll)
	{
		RagdollUpdate(DeltaTime);
	}

	// Cache values
	PreviousVelocity = GetVelocity();
	PreviousAimYaw = AimingRotation.Yaw;
}

void AALSBaseCharacter::RagdollStart()
{
	if (RagdollStateChangedDelegate.IsBound())
	{
		RagdollStateChangedDelegate.Broadcast(true);
	}

	/** When Networked, disables replicate movement and resets TargetRagdollLocation
	and if the host is a dedicated server, change character mesh optimisation option to avoid z-location bug*/
	MyCharacterMovementComponent->bIgnoreClientMovementErrorChecksAndCorrection = 1;

	if (UKismetSystemLibrary::IsDedicatedServer(GetWorld()))
	{
		DefVisBasedTickOp = GetMesh()->VisibilityBasedAnimTickOption;
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	if (HasAuthority()) TargetRagdollLocation = GetMesh()->GetSocketLocation(NAME_Pelvis);

	// Disable URO
	bPreRagdollURO = GetMesh()->bEnableUpdateRateOptimizations;
	GetMesh()->bEnableUpdateRateOptimizations = false;

	// Step 1: Clear the Character Movement Mode and set the Movement State to Ragdoll
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	SetMovementState(EALSMovementState::Ragdoll);

	// Step 2: Disable capsule collision and enable mesh physics simulation starting from the pelvis.
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionObjectType(ECC_PhysicsBody);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetMesh()->SetAllBodiesBelowSimulatePhysics(NAME_Pelvis, true, true);

	// Step 3: Stop any active montages.
	if (GetMesh()->GetAnimInstance())
	{
		GetMesh()->GetAnimInstance()->Montage_Stop(0.2f);
	}

	// Fixes character mesh is showing default A pose for a split-second just before ragdoll ends in listen server games
	GetMesh()->bOnlyAllowAutonomousTickPose = true;

	SetReplicateMovement(false);
}

bool AALSBaseCharacter::IsRagdollSettled() const
{
	return GetMovementState() == EALSMovementState::Ragdoll && bRagdollOnGround
		&& LastRagdollVelocity.SizeSquared() <= FMath::Square(150.f);
}

void AALSBaseCharacter::RagdollEnd()
{
	bHasRagdollNetworkTarget = false;
	/** Re-enable Replicate Movement and if the host is a dedicated server set mesh visibility based anim
	tick option back to default*/

	if (UKismetSystemLibrary::IsDedicatedServer(GetWorld()))
	{
		GetMesh()->VisibilityBasedAnimTickOption = DefVisBasedTickOp;
	}

	GetMesh()->bEnableUpdateRateOptimizations = bPreRagdollURO;

	// Revert back to default settings
	MyCharacterMovementComponent->bIgnoreClientMovementErrorChecksAndCorrection = 0;
	GetMesh()->bOnlyAllowAutonomousTickPose = false;
	SetReplicateMovement(true);

	// Step 1: Save a snapshot of the current Ragdoll Pose for use in AnimGraph to blend out of the ragdoll
	auto* RagdollMesh = GetMesh();
	FPoseSnapshot RagdollPose;
	FTransform RagdollPoseRootWorld;
	if (RagdollMesh->GetAnimInstance() && RagdollMesh->GetSkeletalMeshAsset() && RagdollMesh->GetNumComponentSpaceTransforms() > 0)
	{
		RagdollMesh->SnapshotPose(RagdollPose);
		if (RagdollPose.bIsValid)
			RagdollPoseRootWorld = RagdollPose.LocalTransforms[0] * RagdollMesh->GetComponentTransform();
	}
	RagdollMesh->SetAllBodiesSimulatePhysics(false);
	if (const auto* Recovery = PendingRagdollRecovery)
	{
		bRagdollOnGround = Recovery->bOnGround;
		bRagdollFaceUp = Recovery->bFaceUp;
		LastRagdollVelocity = Recovery->Velocity;
		SetActorLocationAndRotation(Recovery->Location, Recovery->Rotation, false, nullptr, ETeleportType::TeleportPhysics);
		TargetRotation = Recovery->Rotation;
		MyCharacterMovementComponent->DiscardMovementBeforeRagdollRecovery();
		RagdollMesh->SetRelativeLocationAndRotation(GetBaseTranslationOffset(), GetBaseRotationOffset(),
			false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (RagdollPose.bIsValid)
	{
		if (auto* RagdollAnimInstance = RagdollMesh->GetAnimInstance())
		{
			RagdollPose.LocalTransforms[0] = RagdollPoseRootWorld.GetRelativeTransform(RagdollMesh->GetComponentTransform());
			RagdollPose.SnapshotName = NAME_RagdollPose;
			RagdollAnimInstance->AddPoseSnapshot(NAME_RagdollPose) = MoveTemp(RagdollPose);
		}
	}

	// Step 2: If the ragdoll is on the ground, set the movement mode to walking and play a Get Up animation.
	// If not, set the movement mode to falling and update the character movement velocity to match the last ragdoll velocity.
	if (bRagdollOnGround)
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		if (GetMesh()->GetAnimInstance())
		{
			GetMesh()->GetAnimInstance()->Montage_Play(GetGetUpAnimation(bRagdollFaceUp), 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, true);
		}
	}
	else
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		GetCharacterMovement()->Velocity = LastRagdollVelocity;
	}

	// Step 3: Re-Enable capsule collision.
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetMesh()->SetCollisionObjectType(ECC_Pawn);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	if (RagdollStateChangedDelegate.IsBound())
	{
		RagdollStateChangedDelegate.Broadcast(false);
	}
}



void AALSBaseCharacter::SetMovementState(const EALSMovementState NewState, bool bForce)
{
	if (bForce || MovementState != NewState)
	{
		PrevMovementState = MovementState;
		MovementState = NewState;
		OnMovementStateChanged(PrevMovementState);
	}
}

void AALSBaseCharacter::SetMovementAction(const EALSMovementAction NewAction, bool bForce)
{
	if (bForce || MovementAction != NewAction)
	{
		const EALSMovementAction Prev = MovementAction;
		MovementAction = NewAction;
		OnMovementActionChanged(Prev);
	}
}

void AALSBaseCharacter::SetStance(const EALSStance NewStance, bool bForce)
{
	if (bForce || Stance != NewStance)
	{
		const EALSStance Prev = Stance;
		Stance = NewStance;
		OnStanceChanged(Prev);
	}
}

void AALSBaseCharacter::SetOverlayOverrideState(int32 NewState)
{
	OverlayOverrideState = NewState;
}

void AALSBaseCharacter::SetGait(const EALSGait NewGait, bool bForce)
{
	if (bForce || Gait != NewGait)
	{
		const EALSGait Prev = Gait;
		Gait = NewGait;
		OnGaitChanged(Prev);
	}
}


void AALSBaseCharacter::SetDesiredStance(EALSStance NewStance)
{
	DesiredStance = NewStance;
	if (GetLocalRole() == ROLE_AutonomousProxy)
	{
		Server_SetDesiredStance(NewStance);
	}
}

void AALSBaseCharacter::Server_SetDesiredStance_Implementation(EALSStance NewStance)
{
	if ((NewStance != EALSStance::Standing && NewStance != EALSStance::Crouching)) return;
	QueueClientStateCommand(0, static_cast<uint8>(NewStance));
}

void AALSBaseCharacter::SetDesiredGait(const EALSGait NewGait)
{
	DesiredGait = NewGait;
	if (GetLocalRole() == ROLE_AutonomousProxy)
	{
		Server_SetDesiredGait(NewGait);
	}
}

void AALSBaseCharacter::Server_SetDesiredGait_Implementation(EALSGait NewGait)
{
	if ((NewGait != EALSGait::Walking && NewGait != EALSGait::Running && NewGait != EALSGait::Sprinting)) return;
	QueueClientStateCommand(1, static_cast<uint8>(NewGait));
}

void AALSBaseCharacter::SetDesiredRotationMode(EALSRotationMode NewRotMode)
{
	DesiredRotationMode = NewRotMode;
	if (GetLocalRole() == ROLE_AutonomousProxy)
	{
		Server_SetDesiredRotationMode(NewRotMode);
	}
}

void AALSBaseCharacter::Server_SetDesiredRotationMode_Implementation(EALSRotationMode NewRotMode)
{
	// Aiming is derived from the project's GAS state, never from a locomotion RPC.
	if ((NewRotMode != EALSRotationMode::VelocityDirection && NewRotMode != EALSRotationMode::LookingDirection)) return;
	QueueClientStateCommand(2, static_cast<uint8>(NewRotMode));
}

void AALSBaseCharacter::SetRotationMode(const EALSRotationMode NewRotationMode, bool bForce)
{
	if (bForce || RotationMode != NewRotationMode)
	{
		const EALSRotationMode Prev = RotationMode;
		RotationMode = NewRotationMode;
		OnRotationModeChanged(Prev);

	}
}




void AALSBaseCharacter::SetViewMode(const EALSViewMode NewViewMode, bool bForce)
{
	if (bForce || ViewMode != NewViewMode)
	{
		const EALSViewMode Prev = ViewMode;
		ViewMode = NewViewMode;
		OnViewModeChanged(Prev);

		if (GetLocalRole() == ROLE_AutonomousProxy)
		{
			Server_SetViewMode(NewViewMode, bForce);
		}
	}
}

void AALSBaseCharacter::Server_SetViewMode_Implementation(EALSViewMode NewViewMode, bool bForce)
{
	if ((NewViewMode != EALSViewMode::FirstPerson && NewViewMode != EALSViewMode::ThirdPerson)) return;
	QueueClientStateCommand(3, static_cast<uint8>(NewViewMode));
}

void AALSBaseCharacter::SetOverlayState(const EALSOverlayState NewState, bool bForce)
{
	if (bForce || OverlayState != NewState)
	{
		const EALSOverlayState Prev = OverlayState;
		OverlayState = NewState;
		OnOverlayStateChanged(Prev);

	}
}

void AALSBaseCharacter::SetGroundedEntryState(EALSGroundedEntryState NewState)
{
	GroundedEntryState = NewState;
}




void AALSBaseCharacter::EventOnLanded()
{
	const float VelZ = FMath::Abs(GetCharacterMovement()->Velocity.Z);

	if (bRagdollOnLand && VelZ > RagdollOnLandVelocity)
	{
		ReplicatedRagdollStart();
	}
	else if (bBreakfallOnLand && bHasMovementInput && VelZ >= BreakfallOnLandVelocity)
	{
		OnBreakfall();
	}
	else
	{
		GetCharacterMovement()->BrakingFrictionFactor = bHasMovementInput ? 0.5f : 3.0f;

		// After 0.5 secs, reset braking friction factor to zero
		GetWorldTimerManager().SetTimer(OnLandedFrictionResetTimer, this,
		                                &AALSBaseCharacter::OnLandFrictionReset, 0.5f, false);
	}
}

void AALSBaseCharacter::Multicast_OnLanded_Implementation()
{
	if (!IsLocallyControlled())
	{
		EventOnLanded();
	}
}

void AALSBaseCharacter::EventOnJumped()
{
	// Set the new In Air Rotation to the velocity rotation if speed is greater than 100.
	InAirRotation = Speed > 100.0f ? LastVelocityRotation : GetActorRotation();

	OnJumpedDelegate.Broadcast();
}



void AALSBaseCharacter::Multicast_PlayMontage_Implementation(UAnimMontage* Montage, float PlayRate)
{
	if (IsValid(Montage) && FMath::IsFinite(PlayRate) && PlayRate > 0.f && GetMesh()->GetAnimInstance())
	{
		GetMesh()->GetAnimInstance()->Montage_Play(Montage, PlayRate);
	}
}

void AALSBaseCharacter::Multicast_OnJumped_Implementation()
{
	if (!IsLocallyControlled())
	{
		EventOnJumped();
	}
}



void AALSBaseCharacter::Multicast_RagdollStart_Implementation()
{
	RagdollStart();
}



void AALSBaseCharacter::Multicast_RagdollEnd_Implementation(const FALSRagdollRecovery& Recovery)
{
	if (GetMovementState() != EALSMovementState::Ragdoll) return;
	TGuardValue<const FALSRagdollRecovery*> RecoveryGuard(PendingRagdollRecovery, &Recovery);
	RagdollEnd();
}

void AALSBaseCharacter::SetActorLocationAndTargetRotation(FVector NewLocation, FRotator NewRotation)
{
	SetActorLocationAndRotation(NewLocation, NewRotation);
	TargetRotation = NewRotation;
}

void AALSBaseCharacter::SetMovementModel()
{
	const FString ContextString = GetFullName();
	FALSMovementStateSettings* OutRow =
		MovementModel.DataTable->FindRow<FALSMovementStateSettings>(MovementModel.RowName, ContextString);
	check(OutRow);
	MovementData = *OutRow;
}

void AALSBaseCharacter::ForceUpdateCharacterState()
{
	SetGait(DesiredGait, true);
	SetStance(DesiredStance, true);
	SetRotationMode(DesiredRotationMode, true);
	SetViewMode(ViewMode, true);
	SetOverlayState(OverlayState, true);
	SetMovementState(MovementState, true);
	SetMovementAction(MovementAction, true);
}

FALSMovementSettings AALSBaseCharacter::GetTargetMovementSettings() const
{
	if (RotationMode == EALSRotationMode::VelocityDirection)
	{
		if (Stance == EALSStance::Standing)
		{
			return MovementData.VelocityDirection.Standing;
		}
		if (Stance == EALSStance::Crouching)
		{
			return MovementData.VelocityDirection.Crouching;
		}
	}
	else if (RotationMode == EALSRotationMode::LookingDirection)
	{
		if (Stance == EALSStance::Standing)
		{
			return MovementData.LookingDirection.Standing;
		}
		if (Stance == EALSStance::Crouching)
		{
			return MovementData.LookingDirection.Crouching;
		}
	}
	else if (RotationMode == EALSRotationMode::Aiming)
	{
		if (Stance == EALSStance::Standing)
		{
			return MovementData.Aiming.Standing;
		}
		if (Stance == EALSStance::Crouching)
		{
			return MovementData.Aiming.Crouching;
		}
	}

	// Default to velocity dir standing
	return MovementData.VelocityDirection.Standing;
}

bool AALSBaseCharacter::CanSprint() const
{
	// Determine if the character is currently able to sprint based on the Rotation mode and current acceleration
	// (input) rotation. If the character is in the Looking Rotation mode, only allow sprinting if there is full
	// movement input and it is faced forward relative to the camera + or - 50 degrees.

	if (!bHasMovementInput || RotationMode == EALSRotationMode::Aiming)
	{
		return false;
	}

	const bool bValidInputAmount = MovementInputAmount > 0.9f;

	if (RotationMode == EALSRotationMode::VelocityDirection)
	{
		return bValidInputAmount;
	}

	if (RotationMode == EALSRotationMode::LookingDirection)
	{
		const FRotator AccRot = ReplicatedCurrentAcceleration.ToOrientationRotator();
		FRotator Delta = AccRot - AimingRotation;
		Delta.Normalize();

		return bValidInputAmount && FMath::Abs(Delta.Yaw) < 50.0f;
	}

	return false;
}

FVector AALSBaseCharacter::GetMovementInput() const
{
	return ReplicatedCurrentAcceleration;
}

float AALSBaseCharacter::GetAnimCurveValue(FName CurveName) const
{
	if (GetMesh()->GetAnimInstance())
	{
		return GetMesh()->GetAnimInstance()->GetCurveValue(CurveName);
	}

	return 0.0f;
}

void AALSBaseCharacter::SetVisibleMesh(USkeletalMesh* NewVisibleMesh)
{
	if (!HasAuthority() || !IsValid(NewVisibleMesh)) return;
	if (VisibleMesh != NewVisibleMesh)
	{
		const USkeletalMesh* Prev = VisibleMesh;
		VisibleMesh = NewVisibleMesh;
		OnVisibleMeshChanged(Prev);


	}
}



void AALSBaseCharacter::SetRightShoulder(bool bNewRightShoulder)
{
	bRightShoulder = bNewRightShoulder;
	if (CameraBehavior)
	{
		CameraBehavior->bRightShoulder = bRightShoulder;
	}
}

ECollisionChannel AALSBaseCharacter::GetThirdPersonTraceParams(FVector& TraceOrigin, float& TraceRadius)
{
	TraceOrigin = GetActorLocation();
	TraceRadius = 10.0f;
	return ECC_Visibility;
}

FTransform AALSBaseCharacter::GetThirdPersonPivotTarget()
{
	return GetActorTransform();
}

FVector AALSBaseCharacter::GetFirstPersonCameraTarget()
{
	return GetMesh()->GetSocketLocation(NAME_FP_Camera);
}

void AALSBaseCharacter::GetCameraParameters(float& TPFOVOut, float& FPFOVOut, bool& bRightShoulderOut) const
{
	TPFOVOut = ThirdPersonFOV;
	FPFOVOut = FirstPersonFOV;
	bRightShoulderOut = bRightShoulder;
}

FTransform AALSBaseCharacter::GetRagdollPelvisTransform() const
{
	const auto* PelvisBody = GetMesh()->GetBodyInstance(NAME_Pelvis, false);
	return PelvisBody && PelvisBody->IsInstanceSimulatingPhysics()
		? PelvisBody->GetUnrealWorldTransform() : GetMesh()->GetSocketTransform(NAME_Pelvis);
}

void AALSBaseCharacter::OnRep_TargetRagdollLocation()
{
	bHasRagdollNetworkTarget = !TargetRagdollLocation.ContainsNaN();
}

void AALSBaseCharacter::RagdollUpdate(float DeltaSeconds)
{
	GetMesh()->bOnlyAllowAutonomousTickPose = false;

	// Set the Last Ragdoll Velocity.
	const FVector NewRagdollVel = GetMesh()->GetPhysicsLinearVelocity(NAME_root);
	if (NewRagdollVel.ContainsNaN()) return;
	LastRagdollVelocity = (NewRagdollVel != FVector::ZeroVector || IsLocallyControlled())
		                      ? NewRagdollVel
		                      : LastRagdollVelocity / 2;

	// Use the Ragdoll Velocity to scale the ragdoll's joint strength for physical animation.
	const float SpringValue = FMath::GetMappedRangeValueClamped<float, float>({0.0f, 1000.0f}, {0.0f, 25000.0f},
	                                                            LastRagdollVelocity.Size());
	GetMesh()->SetAllMotorsAngularDriveParams(SpringValue, 0.0f, 0.0f, false);

	// Disable Gravity if falling faster than -4000 to prevent continual acceleration.
	// This also prevents the ragdoll from going through the floor.
	const bool bEnableGrav = LastRagdollVelocity.Z > -4000.0f;
	GetMesh()->SetEnableGravity(bEnableGrav);

	// Update the Actor location to follow the ragdoll.
	SetActorLocationDuringRagdoll(DeltaSeconds);
}

void AALSBaseCharacter::SetActorLocationDuringRagdoll(float DeltaSeconds)
{
	const FTransform LocalPelvisPose = GetRagdollPelvisTransform();
	FVector LocalPelvisLocation = LocalPelvisPose.GetLocation();
	if (LocalPelvisLocation.ContainsNaN()) return;
	if (HasAuthority())
	{
		// Server physics owns the capsule target; clients never supply body coordinates.
		TargetRagdollLocation = LocalPelvisLocation;
	}
	else if (bHasRagdollNetworkTarget && DeltaSeconds > 0.f
		&& FVector::DistSquared(LocalPelvisLocation, TargetRagdollLocation) > FMath::Square(15.f))
	{
		const FVector CorrectedLocation = FMath::VInterpTo(LocalPelvisLocation, TargetRagdollLocation, DeltaSeconds, 7.f);
		const FVector BodyOffset = (CorrectedLocation - LocalPelvisLocation).GetClampedToMaxSize(650.f * DeltaSeconds);
		GetMesh()->ForEachBodyBelow(NAME_None, true, false, [&BodyOffset](FBodyInstance* RagdollBody)
		{
			if (!RagdollBody || !RagdollBody->IsInstanceSimulatingPhysics()) return;
			FTransform BodyPose = RagdollBody->GetUnrealWorldTransform();
			BodyPose.AddToTranslation(BodyOffset);
			RagdollBody->SetBodyTransform(BodyPose, ETeleportType::TeleportPhysics, false);
		});
		LocalPelvisLocation += BodyOffset;
	}

	// Determine whether the ragdoll is facing up or down and set the target rotation accordingly.
	const FRotator PelvisRot = LocalPelvisPose.Rotator();
	if (PelvisRot.ContainsNaN()) return;

	if (bReversedPelvis) {
		bRagdollFaceUp = PelvisRot.Roll > 0.0f;
	} else
	{
		bRagdollFaceUp = PelvisRot.Roll < 0.0f;
	}


	const FRotator TargetRagdollRotation(0.0f, bRagdollFaceUp ? PelvisRot.Yaw - 180.0f : PelvisRot.Yaw, 0.0f);

	// Trace downward from the target location to offset the target location,
	// preventing the lower half of the capsule from going through the floor when the ragdoll is laying on the ground.
	const FVector TraceVect(LocalPelvisLocation.X, LocalPelvisLocation.Y,
	                        LocalPelvisLocation.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());

	UWorld* World = GetWorld();
	check(World);

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult HitResult;
	const bool bHit = World->LineTraceSingleByChannel(HitResult, LocalPelvisLocation, TraceVect,
	                                                  ECC_Visibility, Params);

	if (ALSDebugComponent && ALSDebugComponent->GetShowTraces())
	{
		UALSDebugComponent::DrawDebugLineTraceSingle(World,
		                                             LocalPelvisLocation,
		                                             TraceVect,
		                                             EDrawDebugTrace::Type::ForOneFrame,
		                                             bHit,
		                                             HitResult,
		                                             FLinearColor::Red,
		                                             FLinearColor::Green,
		                                             1.0f);
	}

	bRagdollOnGround = HitResult.IsValidBlockingHit();
	FVector NewRagdollLoc = LocalPelvisLocation;

	if (bRagdollOnGround)
	{
		const float ImpactDistZ = FMath::Abs(HitResult.ImpactPoint.Z - HitResult.TraceStart.Z);
		NewRagdollLoc.Z += GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - ImpactDistZ + 2.0f;
	}
	SetActorLocationAndTargetRotation(NewRagdollLoc, TargetRagdollRotation);
}

void AALSBaseCharacter::PostNetReceive()
{
	Super::PostNetReceive();

	// A predicted transition can match the incoming mode and skip OnMovementModeChanged.
	if (MyCharacterMovementComponent && MyCharacterMovementComponent->UsesReplicatedLocomotion() &&
		(MovementState == EALSMovementState::Grounded || MovementState == EALSMovementState::InAir ||
		 MovementState == EALSMovementState::None))
	{
		ApplyLocomotionMode(this, MyCharacterMovementComponent->GetPresentationMovementMode());
	}
}

void AALSBaseCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	// Mantle and ragdoll recovery explicitly restore a local mode before replication catches up.
	if (MyCharacterMovementComponent && MyCharacterMovementComponent->UsesReplicatedLocomotion() &&
		MovementState != EALSMovementState::Mantling && MovementState != EALSMovementState::Ragdoll)
	{
		return;
	}
	ApplyLocomotionMode(this, GetCharacterMovement()->MovementMode);
}

void AALSBaseCharacter::OnMovementStateChanged(const EALSMovementState PreviousState)
{
	bTrackingAirHeading = false;
	if (MovementState == EALSMovementState::InAir)
	{
		if (MovementAction == EALSMovementAction::None)
		{
			// If the character enters the air, set the In Air Rotation and uncrouch if crouched.
			InAirRotation = GetActorRotation();
			if (Stance == EALSStance::Crouching)
			{
				UnCrouch();
			}
		}
		else if (MovementAction == EALSMovementAction::Rolling)
		{
			// If the character is currently rolling, enable the ragdoll.
			ReplicatedRagdollStart();
		}
	}

	if (CameraBehavior)
	{
		CameraBehavior->MovementState = MovementState;
	}
}

void AALSBaseCharacter::OnMovementActionChanged(const EALSMovementAction PreviousAction)
{
	// Make the character crouch if performing a roll.
	if (MovementAction == EALSMovementAction::Rolling)
	{
		Crouch();
	}

	if (PreviousAction == EALSMovementAction::Rolling)
	{
		if (DesiredStance == EALSStance::Standing)
		{
			UnCrouch();
		}
		else if (DesiredStance == EALSStance::Crouching)
		{
			Crouch();
		}
	}

	if (CameraBehavior)
	{
		CameraBehavior->MovementAction = MovementAction;
	}
}

void AALSBaseCharacter::OnStanceChanged(const EALSStance PreviousStance)
{
	if (CameraBehavior)
	{
		CameraBehavior->Stance = Stance;
	}

	MyCharacterMovementComponent->SetMovementSettings(GetTargetMovementSettings());
}

void AALSBaseCharacter::OnRotationModeChanged(EALSRotationMode PreviousRotationMode)
{
	if (RotationMode == EALSRotationMode::VelocityDirection && ViewMode == EALSViewMode::FirstPerson)
	{
		// If the new rotation mode is Velocity Direction and the character is in First Person,
		// set the viewmode to Third Person.
		SetViewMode(EALSViewMode::ThirdPerson);
	}

	if (CameraBehavior)
	{
		CameraBehavior->SetRotationMode(RotationMode);
	}

	MyCharacterMovementComponent->SetMovementSettings(GetTargetMovementSettings());
}

void AALSBaseCharacter::OnGaitChanged(const EALSGait PreviousGait)
{
	if (CameraBehavior)
	{
		CameraBehavior->Gait = Gait;
	}
}

void AALSBaseCharacter::OnViewModeChanged(const EALSViewMode PreviousViewMode)
{
	if (ViewMode == EALSViewMode::ThirdPerson)
	{
		if (RotationMode == EALSRotationMode::VelocityDirection || RotationMode == EALSRotationMode::LookingDirection)
		{
			// If Third Person, set the rotation mode back to the desired mode.
			SetRotationMode(DesiredRotationMode);
		}
	}
	else if (ViewMode == EALSViewMode::FirstPerson && RotationMode == EALSRotationMode::VelocityDirection)
	{
		// If First Person, set the rotation mode to looking direction if currently in the velocity direction mode.
		SetRotationMode(EALSRotationMode::LookingDirection);
	}

	if (CameraBehavior)
	{
		CameraBehavior->ViewMode = ViewMode;
	}
}

void AALSBaseCharacter::OnOverlayStateChanged(const EALSOverlayState PreviousState)
{
}

void AALSBaseCharacter::OnVisibleMeshChanged(const USkeletalMesh* PrevVisibleMesh)
{
	// Update the Skeletal Mesh before we update materials and anim bp variables
	GetMesh()->SetSkeletalMesh(VisibleMesh);

	// Reset materials to their new mesh defaults
	if (GetMesh() != nullptr)
	{
		for (int32 MaterialIndex = 0; MaterialIndex < GetMesh()->GetNumMaterials(); ++MaterialIndex)
		{
			GetMesh()->SetMaterial(MaterialIndex, nullptr);
		}
	}

	// Force set variables. This ensures anim instance & character stay synchronized on mesh changes
	ForceUpdateCharacterState();
}

void AALSBaseCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	SetStance(EALSStance::Crouching);
}

void AALSBaseCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);

	SetStance(EALSStance::Standing);
}

void AALSBaseCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	if (IsLocallyControlled())
	{
		EventOnJumped();
	}
	if (HasAuthority())
	{
		Multicast_OnJumped();
	}
}

void AALSBaseCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	if (IsLocallyControlled())
	{
		EventOnLanded();
	}
	if (HasAuthority())
	{
		Multicast_OnLanded();
	}
}

void AALSBaseCharacter::OnLandFrictionReset()
{
	// Reset the braking friction
	GetCharacterMovement()->BrakingFrictionFactor = 0.0f;
}

void AALSBaseCharacter::SetEssentialValues(float DeltaTime)
{
	if (GetLocalRole() != ROLE_SimulatedProxy)
	{
		ReplicatedCurrentAcceleration = GetCharacterMovement()->GetCurrentAcceleration();
		ReplicatedControlRotation = GetControlRotation();
		EasedMaxAcceleration = GetCharacterMovement()->GetMaxAcceleration();
	}
	else
	{
		EasedMaxAcceleration = GetCharacterMovement()->GetMaxAcceleration() != 0
			                       ? GetCharacterMovement()->GetMaxAcceleration()
			                       : EasedMaxAcceleration / 2;
	}

	// Interp AimingRotation to current control rotation for smooth character rotation movement. Decrease InterpSpeed
	// for slower but smoother movement.
	const FRotator PreviousAim = AimingRotation;
	AimingRotation = FMath::QInterpTo(AimingRotation.Quaternion(), ReplicatedControlRotation.Quaternion(), DeltaTime, 30).Rotator();

	// These values represent how the capsule is moving as well as how it wants to move, and therefore are essential
	// for any data driven animation system. They are also used throughout the system for various functions,
	// so I found it is easiest to manage them all in one place.

	const FVector CurrentVel = GetVelocity();

	// Set the amount of Acceleration.
	const FVector NewAcceleration = DeltaTime > UE_SMALL_NUMBER && FMath::IsFinite(DeltaTime)
		? (CurrentVel - PreviousVelocity) / DeltaTime : FVector::ZeroVector;
	Acceleration = NewAcceleration.IsNearlyZero() || IsLocallyControlled() ? NewAcceleration : Acceleration / 2;

	// Determine if the character is moving by getting it's speed. The Speed equals the length of the horizontal (x y)
	// velocity, so it does not take vertical movement into account. If the character is moving, update the last
	// velocity rotation. This value is saved because it might be useful to know the last orientation of movement
	// even after the character has stopped.
	Speed = MyCharacterMovementComponent->ProjectToGravityFloor(CurrentVel).Size();
	bIsMoving = Speed > 1.0f;
	if (bIsMoving)
	{
		LastVelocityRotation = CurrentVel.ToOrientationRotator();
	}

	// Determine if the character has movement input by getting its movement input amount.
	// The Movement Input Amount is equal to the current acceleration divided by the max acceleration so that
	// it has a range of 0-1, 1 being the maximum possible amount of input, and 0 being none.
	// If the character has movement input, update the Last Movement Input Rotation.
	MovementInputAmount = EasedMaxAcceleration > UE_SMALL_NUMBER
		? FMath::Clamp(ReplicatedCurrentAcceleration.Size() / EasedMaxAcceleration, 0.0, 1.0)
		: 0.0;
	bHasMovementInput = MovementInputAmount > 0.0f;
	if (bHasMovementInput)
	{
		LastMovementInputRotation = ReplicatedCurrentAcceleration.ToOrientationRotator();
	}

	// Set the Aim Yaw rate by comparing the current and previous Aim Yaw value, divided by Delta Seconds.
	// This represents the speed the camera is rotating left to right.
	const FQuat Body = GetActorQuat();
	const bool bGravityFrame = MyCharacterMovementComponent->UsesGravityFrame();
	const float PreviousLocalYaw = bGravityFrame ? Body.UnrotateVector(PreviousAim.Vector()).Rotation().Yaw : PreviousAimYaw;
	const float LocalYaw = bGravityFrame ? Body.UnrotateVector(AimingRotation.Vector()).Rotation().Yaw : AimingRotation.Yaw;
	AimYawRate = DeltaTime > UE_SMALL_NUMBER
		? FMath::Abs(FMath::FindDeltaAngleDegrees(PreviousLocalYaw, LocalYaw)) / DeltaTime
		: 0.0;
}

void AALSBaseCharacter::UpdateCharacterMovement()
{
	// Set the Allowed Gait
	const EALSGait AllowedGait = GetAllowedGait();

	// Determine the Actual Gait. If it is different from the current Gait, Set the new Gait Event.
	const EALSGait ActualGait = GetActualGait(AllowedGait);

	if (ActualGait != Gait)
	{
		SetGait(ActualGait);
	}

	// Update the Character Max Walk Speed to the configured speeds based on the currently Allowed Gait.
	MyCharacterMovementComponent->SetAllowedGait(AllowedGait);
}

void AALSBaseCharacter::UpdateGroundedRotation(float DeltaTime)
{
	if (MovementAction == EALSMovementAction::None)
	{
		const bool bGravityFrame = MyCharacterMovementComponent->UsesGravityFrame();
		const FVector GravityUp = -MyCharacterMovementComponent->GetGravityDirection();
		const bool bCanUpdateMovingRot = ((bIsMoving && bHasMovementInput) || Speed > 150.0f) && !HasAnyRootMotion();
		if (bCanUpdateMovingRot)
		{
			// While moving, follow the server. At rest every role must consume its own
			// RotationAmount curve so the turn stays in phase with the planted foot.
			if (bGravityFrame && MyCharacterMovementComponent->UsesReplicatedLocomotion())
			{
				TargetRotation = GetActorRotation();
				return;
			}

			const float GroundedRotationRate = CalculateGroundedRotationRate();
			if (bGravityFrame)
			{
				const bool bVelocityHeading = RotationMode == EALSRotationMode::VelocityDirection ||
					(RotationMode == EALSRotationMode::LookingDirection && Gait == EALSGait::Sprinting);
				const FVector Heading = bVelocityHeading ? GetVelocity() : AimingRotation.Vector();
				InterpCharacterAroundUp(this, Heading, GravityUp, DeltaTime, bVelocityHeading ? GroundedRotationRate : 20.f);
				TargetRotation = GetActorRotation();
			}
			else if (RotationMode == EALSRotationMode::VelocityDirection)
			{
				// Velocity Direction Rotation
				SmoothCharacterRotation({0.0f, LastVelocityRotation.Yaw, 0.0f}, 800.0f, GroundedRotationRate,
				                        DeltaTime);
			}
			else if (RotationMode == EALSRotationMode::LookingDirection)
			{
				// Looking Direction Rotation
				float YawValue;
				if (Gait == EALSGait::Sprinting)
				{
					YawValue = LastVelocityRotation.Yaw;
				}
				else
				{
					// Walking or Running..
					const float YawOffsetCurveVal = GetAnimCurveValue(NAME_YawOffset);
					YawValue = AimingRotation.Yaw + YawOffsetCurveVal;
				}
				SmoothCharacterRotation({0.0f, YawValue, 0.0f}, 500.0f, GroundedRotationRate, DeltaTime);
			}
			else if (RotationMode == EALSRotationMode::Aiming)
			{
				const float ControlYaw = AimingRotation.Yaw;
				SmoothCharacterRotation({0.0f, ControlYaw, 0.0f}, 1000.0f, 20.0f, DeltaTime);
			}
		}
		else
		{
			// Keep the feet planted while the view turns. Only the animation curve and aim limits steer idle yaw.
			if (bGravityFrame && !GetActorUpVector().Equals(GravityUp, UE_SMALL_NUMBER))
			{
				SetActorRotation(FQuat::FindBetweenNormals(GetActorUpVector(), GravityUp) * GetActorQuat());
				TargetRotation = GetActorRotation();
			}

			if ((ViewMode == EALSViewMode::ThirdPerson && RotationMode == EALSRotationMode::Aiming) ||
				ViewMode == EALSViewMode::FirstPerson)
			{
				LimitRotation(-100.0f, 100.0f, 20.0f, DeltaTime);
			}

			// Apply the RotationAmount curve from Turn In Place Animations.
			// The Rotation Amount curve defines how much rotation should be applied each frame,
			// and is calculated for animations that are animated at 30fps.

			const float RotAmountCurve = GetAnimCurveValue(NAME_RotationAmount);

			if (FMath::Abs(RotAmountCurve) > 0.001f)
			{
				if (bGravityFrame)
				{
					// A sparse server tick can sample the peak of the curve for an entire frame.
					// Do not rotate past the view or keep turning after the player reverses direction.
					const float Remaining = GetActorQuat().UnrotateVector(AimingRotation.Vector()).Rotation().Yaw;
					const float Step = FMath::Clamp(RotAmountCurve * DeltaTime * 30.f,
						FMath::Min(0.f, Remaining), FMath::Max(0.f, Remaining));
					SetActorRotation(FQuat(GravityUp, FMath::DegreesToRadians(Step)) * GetActorQuat());
				}
				else if (GetLocalRole() == ROLE_AutonomousProxy)
				{
					TargetRotation.Yaw = UKismetMathLibrary::NormalizeAxis(
						TargetRotation.Yaw + (RotAmountCurve * (DeltaTime / (1.0f / 30.0f))));
					SetActorRotation(TargetRotation);
				}
				else
				{
					AddActorWorldRotation({0, RotAmountCurve * (DeltaTime / (1.0f / 30.0f)), 0});
				}
				TargetRotation = GetActorRotation();
			}
		}
	}
	else if (MovementAction == EALSMovementAction::Rolling)
	{
		// Rolling Rotation (Not allowed on networked games)
		if (!bEnableNetworkOptimizations && bHasMovementInput)
		{
			SmoothCharacterRotation({0.0f, LastMovementInputRotation.Yaw, 0.0f}, 0.0f, 2.0f, DeltaTime);
		}
	}

	// Other actions are ignored...
}

void AALSBaseCharacter::UpdateInAirRotation(float DeltaTime)
{
	const FVector GravityUp = -MyCharacterMovementComponent->GetGravityDirection();
	if (MyCharacterMovementComponent->UsesGravityFrame())
	{
		// SmoothCorrection already applies the server's full orientation on simulated proxies.
		if (MyCharacterMovementComponent->UsesReplicatedLocomotion())
		{
			TargetRotation = InAirRotation = GetActorRotation();
			return;
		}
		FVector Heading = GetActorForwardVector();
		if (IsPoweredFlightActive() || RotationMode == EALSRotationMode::VelocityDirection)
		{
			// Hysteresis in cm/s prevents vertical thrust and quantization noise from steering the character.
			bTrackingAirHeading = Speed > (bTrackingAirHeading ? 2.f : 5.f);
			if (bTrackingAirHeading) Heading = MyCharacterMovementComponent->ProjectToGravityFloor(GetVelocity());
		}
		else if (RotationMode == EALSRotationMode::Aiming)
		{
			Heading = AimingRotation.Vector();
		}
		InterpCharacterAroundUp(this, Heading, GravityUp, DeltaTime,
			RotationMode == EALSRotationMode::Aiming ? 15.0f : 5.0f);
		TargetRotation = GetActorRotation();
		InAirRotation = GetActorRotation();
		return;
	}

	if (MovementAction == EALSMovementAction::None && IsPoweredFlightActive() && !HasAnyRootMotion())
	{
		if (Speed > 0.0f)
		{
			const float FlightYaw = GetVelocity().ToOrientationRotator().Yaw;
			SmoothCharacterRotation({0.0f, FlightYaw, 0.0f}, 0.0f, 5.0f, DeltaTime);
		}
		InAirRotation = GetActorRotation();
		return;
	}

	if (RotationMode == EALSRotationMode::VelocityDirection)
	{
		SmoothCharacterRotation({0.0f, LastVelocityRotation.Yaw, 0.0f}, 0.0f, 5.0f, DeltaTime);
	}
	else if (RotationMode == EALSRotationMode::LookingDirection)
	{
		SmoothCharacterRotation({0.0f, InAirRotation.Yaw, 0.0f}, 0.0f, 5.0f, DeltaTime);
	}
	else if (RotationMode == EALSRotationMode::Aiming)
	{
		// Aiming Rotation
		SmoothCharacterRotation({0.0f, AimingRotation.Yaw, 0.0f}, 0.0f, 15.0f, DeltaTime);
		InAirRotation = GetActorRotation();
	}
}

EALSGait AALSBaseCharacter::GetAllowedGait() const
{
	// Calculate the Allowed Gait. This represents the maximum Gait the character is currently allowed to be in,
	// and can be determined by the desired gait, the rotation mode, the stance, etc. For example,
	// if you wanted to force the character into a walking state while indoors, this could be done here.

	if (Stance == EALSStance::Standing)
	{
		if (RotationMode != EALSRotationMode::Aiming)
		{
			if (DesiredGait == EALSGait::Sprinting)
			{
				return CanSprint() ? EALSGait::Sprinting : EALSGait::Running;
			}
			return DesiredGait;
		}
	}

	// Crouching stance & Aiming rot mode has same behaviour

	if (DesiredGait == EALSGait::Sprinting)
	{
		return EALSGait::Running;
	}

	return DesiredGait;
}

EALSGait AALSBaseCharacter::GetActualGait(EALSGait AllowedGait) const
{
	// Get the Actual Gait. This is calculated by the actual movement of the character,  and so it can be different
	// from the desired gait or allowed gait. For instance, if the Allowed Gait becomes walking,
	// the Actual gait will still be running until the character decelerates to the walking speed.

	const float LocWalkSpeed = MyCharacterMovementComponent->CurrentMovementSettings.WalkSpeed;
	const float LocRunSpeed = MyCharacterMovementComponent->CurrentMovementSettings.RunSpeed;

	if (Speed > LocRunSpeed + 10.0f)
	{
		if (AllowedGait == EALSGait::Sprinting)
		{
			return EALSGait::Sprinting;
		}
		return EALSGait::Running;
	}

	if (Speed >= LocWalkSpeed + 10.0f)
	{
		return EALSGait::Running;
	}

	return EALSGait::Walking;
}

void AALSBaseCharacter::SmoothCharacterRotation(FRotator Target, float TargetInterpSpeed, float ActorInterpSpeed,
                                                float DeltaTime)
{
	// Interpolate the Target Rotation for extra smooth rotation behavior
	TargetRotation =
		FMath::RInterpConstantTo(TargetRotation, Target, DeltaTime, TargetInterpSpeed);
	const FRotator CurrentRotation = GetActorRotation();
	FRotator NewRotation = FMath::RInterpTo(CurrentRotation, TargetRotation, DeltaTime, ActorInterpSpeed);
	if (MaxSmoothedYawRate > 0.f)
	{
		const float MaxYawDelta = MaxSmoothedYawRate * DeltaTime;
		const float YawDelta = FMath::FindDeltaAngleDegrees(CurrentRotation.Yaw, NewRotation.Yaw);
		NewRotation.Yaw = CurrentRotation.Yaw + FMath::Clamp(YawDelta, -MaxYawDelta, MaxYawDelta);
	}
	SetActorRotation(NewRotation);
}

float AALSBaseCharacter::CalculateGroundedRotationRate() const
{
	// Calculate the rotation rate by using the current Rotation Rate Curve in the Movement Settings.
	// Using the curve in conjunction with the mapped speed gives you a high level of control over the rotation
	// rates for each speed. Increase the speed if the camera is rotating quickly for more responsive rotation.

	const float MappedSpeedVal = MyCharacterMovementComponent->GetMappedSpeed();
	const float CurveVal =
		MyCharacterMovementComponent->CurrentMovementSettings.RotationRateCurve->GetFloatValue(MappedSpeedVal);
	const float ClampedAimYawRate = FMath::GetMappedRangeValueClamped<float, float>({0.0f, 300.0f}, {1.0f, 3.0f}, AimYawRate);
	return CurveVal * ClampedAimYawRate;
}

void AALSBaseCharacter::LimitRotation(float AimYawMin, float AimYawMax, float InterpSpeed, float DeltaTime)
{
	if (MyCharacterMovementComponent->UsesGravityFrame())
	{
		const float AimYaw = GetActorQuat().UnrotateVector(AimingRotation.Vector()).Rotation().Yaw;
		const float Excess = AimYaw - FMath::Clamp(AimYaw, AimYawMin, AimYawMax);
		const float Step = FMath::FInterpTo(0.f, Excess, DeltaTime, InterpSpeed);
		SetActorRotation(FQuat(GetActorUpVector(), FMath::DegreesToRadians(Step)) * GetActorQuat());
		TargetRotation = GetActorRotation();
		return;
	}
	// Prevent the character from rotating past a certain angle.
	FRotator Delta = AimingRotation - GetActorRotation();
	Delta.Normalize();
	const float RangeVal = Delta.Yaw;

	if (RangeVal < AimYawMin || RangeVal > AimYawMax)
	{
		const float ControlRotYaw = AimingRotation.Yaw;
		const float TargetYaw = ControlRotYaw + (RangeVal > 0.0f ? AimYawMin : AimYawMax);
		SmoothCharacterRotation({0.0f, TargetYaw, 0.0f}, 0.0f, InterpSpeed, DeltaTime);
	}
}

void AALSBaseCharacter::ForwardMovementAction_Implementation(float Value)
{
	if (MovementState == EALSMovementState::Grounded || MovementState == EALSMovementState::InAir)
	{
		if (MyCharacterMovementComponent->IsZeroGravityFlightActive())
		{
			AddMovementInput(GetControlRotation().Vector(), Value);
			return;
		}
		if (MyCharacterMovementComponent->UsesGravityFrame())
		{
			const FVector Up = -MyCharacterMovementComponent->GetGravityDirection();
			AddMovementInput(ProjectDirectionToUp(GetControlRotation().Vector(), Up), Value);
			return;
		}
		// Default camera relative movement behavior
		const FRotator DirRotator(0.0f, AimingRotation.Yaw, 0.0f);
		AddMovementInput(UKismetMathLibrary::GetForwardVector(DirRotator), Value);
	}
}

void AALSBaseCharacter::RightMovementAction_Implementation(float Value)
{
	if (MovementState == EALSMovementState::Grounded || MovementState == EALSMovementState::InAir)
	{
		if (MyCharacterMovementComponent->IsZeroGravityFlightActive())
		{
			AddMovementInput(FRotationMatrix(GetControlRotation()).GetScaledAxis(EAxis::Y), Value);
			return;
		}
		if (MyCharacterMovementComponent->UsesGravityFrame())
		{
			const FVector Up = -MyCharacterMovementComponent->GetGravityDirection();
			AddMovementInput(FVector::CrossProduct(Up, GetControlRotation().Vector()).GetSafeNormal(), Value);
			return;
		}
		// Default camera relative movement behavior
		const FRotator DirRotator(0.0f, AimingRotation.Yaw, 0.0f);
		AddMovementInput(UKismetMathLibrary::GetRightVector(DirRotator), Value);
	}
}

void AALSBaseCharacter::CameraUpAction_Implementation(float Value)
{
	AddControllerPitchInput(LookUpDownRate * Value);
}

void AALSBaseCharacter::CameraRightAction_Implementation(float Value)
{
	AddControllerYawInput(LookLeftRightRate * Value);
}

void AALSBaseCharacter::JumpAction_Implementation(bool bValue)
{
	if (bValue)
	{
		// Jump Action: Press "Jump Action" to end the ragdoll if ragdolling, stand up if crouching, or jump if standing.
		if (JumpPressedDelegate.IsBound())
		{
			JumpPressedDelegate.Broadcast();
		}

		if (MovementAction == EALSMovementAction::None)
		{
			if (MovementState == EALSMovementState::Grounded)
			{
				if (Stance == EALSStance::Standing)
				{
					Jump();
				}
				else if (Stance == EALSStance::Crouching)
				{
					UnCrouch();
				}
			}
			else if (MovementState == EALSMovementState::Ragdoll)
			{
				ReplicatedRagdollEnd();
			}
		}
	}
	else
	{
		StopJumping();
	}
}

void AALSBaseCharacter::SprintAction_Implementation(bool bValue)
{
	if (bValue)
	{
		SetDesiredGait(EALSGait::Sprinting);
	}
	else
	{
		SetDesiredGait(EALSGait::Running);
	}
}

void AALSBaseCharacter::AimAction_Implementation(bool bValue)
{
	if (bValue)
	{
		// AimAction: Hold "AimAction" to enter the aiming mode, release to revert back the desired rotation mode.
		SetRotationMode(EALSRotationMode::Aiming);
	}
	else
	{
		if (ViewMode == EALSViewMode::ThirdPerson)
		{
			SetRotationMode(DesiredRotationMode);
		}
		else if (ViewMode == EALSViewMode::FirstPerson)
		{
			SetRotationMode(EALSRotationMode::LookingDirection);
		}
	}
}

void AALSBaseCharacter::CameraTapAction_Implementation()
{
	if (ViewMode == EALSViewMode::FirstPerson)
	{
		// Don't swap shoulders on first person mode
		return;
	}

	// Switch shoulders
	SetRightShoulder(!bRightShoulder);
}

void AALSBaseCharacter::CameraHeldAction_Implementation()
{
	// Switch camera mode
	if (ViewMode == EALSViewMode::FirstPerson)
	{
		SetViewMode(EALSViewMode::ThirdPerson);
	}
	else if (ViewMode == EALSViewMode::ThirdPerson)
	{
		SetViewMode(EALSViewMode::FirstPerson);
	}
}

void AALSBaseCharacter::StanceAction_Implementation()
{
	// Stance Action: Press "Stance Action" to toggle Standing / Crouching, double tap to Roll.

	if (MovementAction != EALSMovementAction::None)
	{
		return;
	}

	UWorld* World = GetWorld();
	check(World);

	const float PrevStanceInputTime = LastStanceInputTime;
	LastStanceInputTime = World->GetTimeSeconds();

	if (LastStanceInputTime - PrevStanceInputTime <= RollDoubleTapTimeout)
	{
		// Roll
		Replicated_PlayMontage(GetRollAnimation(), 1.15f);

		if (Stance == EALSStance::Standing)
		{
			SetDesiredStance(EALSStance::Crouching);
		}
		else if (Stance == EALSStance::Crouching)
		{
			SetDesiredStance(EALSStance::Standing);
		}
		return;
	}

	if (MovementState == EALSMovementState::Grounded)
	{
		if (Stance == EALSStance::Standing)
		{
			SetDesiredStance(EALSStance::Crouching);
			Crouch();
		}
		else if (Stance == EALSStance::Crouching)
		{
			SetDesiredStance(EALSStance::Standing);
			UnCrouch();
		}
	}

	// Notice: MovementState == EALSMovementState::InAir case is removed
}

void AALSBaseCharacter::WalkAction_Implementation()
{
	if (DesiredGait == EALSGait::Walking)
	{
		SetDesiredGait(EALSGait::Running);
	}
	else if (DesiredGait == EALSGait::Running)
	{
		SetDesiredGait(EALSGait::Walking);
	}
}

void AALSBaseCharacter::RagdollAction_Implementation()
{
	// Ragdoll Action: Press "Ragdoll Action" to toggle the ragdoll state on or off.

	if (GetMovementState() == EALSMovementState::Ragdoll)
	{
		ReplicatedRagdollEnd();
	}
	else
	{
		ReplicatedRagdollStart();
	}
}

void AALSBaseCharacter::VelocityDirectionAction_Implementation()
{
	// Select Rotation Mode: Switch the desired (default) rotation mode to Velocity or Looking Direction.
	// This will be the mode the character reverts back to when un-aiming
	SetDesiredRotationMode(EALSRotationMode::VelocityDirection);
	SetRotationMode(EALSRotationMode::VelocityDirection);
}

void AALSBaseCharacter::LookingDirectionAction_Implementation()
{
	SetDesiredRotationMode(EALSRotationMode::LookingDirection);
	SetRotationMode(EALSRotationMode::LookingDirection);
}

void AALSBaseCharacter::ReplicatedRagdollStart()
{
	if (HasAuthority())
	{
		Multicast_RagdollStart();
	}
}

void AALSBaseCharacter::ReplicatedRagdollEnd()
{
	if (HasAuthority() && GetMovementState() == EALSMovementState::Ragdoll)
	{
		RagdollUpdate(0.f);
		FALSRagdollRecovery Recovery;
		Recovery.Location = GetActorLocation();
		Recovery.Rotation = GetActorRotation();
		Recovery.Velocity = LastRagdollVelocity;
		Recovery.bOnGround = bRagdollOnGround;
		Recovery.bFaceUp = bRagdollFaceUp;
		Multicast_RagdollEnd(Recovery);
		ForceNetUpdate();
	}
}

void AALSBaseCharacter::OnRep_RotationMode(EALSRotationMode PrevRotMode)
{
	OnRotationModeChanged(PrevRotMode);
}

void AALSBaseCharacter::OnRep_ViewMode(EALSViewMode PrevViewMode)
{
	OnViewModeChanged(PrevViewMode);
}

void AALSBaseCharacter::OnRep_OverlayState(EALSOverlayState PrevOverlayState)
{
	OnOverlayStateChanged(PrevOverlayState);
}

void AALSBaseCharacter::OnRep_VisibleMesh(const USkeletalMesh* PreviousSkeletalMesh)
{
	OnVisibleMeshChanged(PreviousSkeletalMesh);
}


bool AALSBaseCharacter::CanAcceptClientLocomotion() const
{
	return HasAuthority() && GetController() && GetMovementState() != EALSMovementState::Ragdoll
		&& GetMovementState() != EALSMovementState::Mantling;
}

bool AALSBaseCharacter::AcceptClientStateCommand(uint8 Command)
{
	if (Command >= UE_ARRAY_COUNT(NextClientStateCommandTime) || !CanAcceptClientLocomotion()
		|| !GetWorld() || !FMath::IsFinite(ClientStateCommandInterval) || ClientStateCommandInterval < .01f) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextClientStateCommandTime[Command]) return false;
	NextClientStateCommandTime[Command] = Now + ClientStateCommandInterval;
	return true;
}


void AALSBaseCharacter::QueueClientStateCommand(uint8 Command, uint8 Value)
{
	if (!HasAuthority() || !GetController() || Command >= UE_ARRAY_COUNT(PendingClientStateCommands)) return;
	if (PendingClientStateController.Get() != GetController())
	{
		for (auto& Pending : PendingClientStateCommands) Pending.Reset();
		PendingClientStateController = GetController();
	}
	// Fixed-size coalescing: clients cannot grow a queue while an action blocks locomotion.
	PendingClientStateCommands[Command] = Value;
	ProcessPendingClientStateCommands();
}

void AALSBaseCharacter::ProcessPendingClientStateCommands()
{
	if (!HasAuthority()) return;
	if (!GetController() || PendingClientStateController.Get() != GetController())
	{
		for (auto& Pending : PendingClientStateCommands) Pending.Reset();
		PendingClientStateController.Reset();
		return;
	}
	for (uint8 Command = 0; Command < UE_ARRAY_COUNT(PendingClientStateCommands); ++Command)
	{
		auto& Pending = PendingClientStateCommands[Command];
		if (!Pending.IsSet() || !AcceptClientStateCommand(Command)) continue;
		const uint8 Value = Pending.GetValue();
		Pending.Reset(); // State callbacks must not apply this intent twice.
		switch (Command)
		{
		case 0: SetDesiredStance(static_cast<EALSStance>(Value)); break;
		case 1: SetDesiredGait(static_cast<EALSGait>(Value)); break;
		case 2:
			SetDesiredRotationMode(static_cast<EALSRotationMode>(Value));
			if (GetRotationMode() != EALSRotationMode::Aiming) SetRotationMode(static_cast<EALSRotationMode>(Value));
			break;
		case 3: SetViewMode(static_cast<EALSViewMode>(Value)); break;
		}
	}
}
