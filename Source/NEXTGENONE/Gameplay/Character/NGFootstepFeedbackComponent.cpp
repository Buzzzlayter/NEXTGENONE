#include "Gameplay/Character/NGFootstepFeedbackComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/Space/NGPlayableAsteroid.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

UNGFootstepFeedbackComponent::UNGFootstepFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 0.033f;
}

void UNGFootstepFeedbackComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (!TryBindMechAnim())
	{
		SetComponentTickEnabled(true);
	}
}

void UNGFootstepFeedbackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindMechAnim();
	Super::EndPlay(EndPlayReason);
}

bool UNGFootstepFeedbackComponent::TryBindMechAnim()
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	UNGMechAnimInstance* MechAnim = Mesh ? Cast<UNGMechAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (!MechAnim) return false;

	if (BoundMechAnim.Get() == MechAnim && MechStepHandle.IsValid()) return true;
	UnbindMechAnim();
	BoundMechAnim = MechAnim;
	MechStepHandle = MechAnim->OnFootStep.AddUObject(this, &UNGFootstepFeedbackComponent::HandleMechFootStep);
	SetComponentTickEnabled(false);
	return true;
}

void UNGFootstepFeedbackComponent::UnbindMechAnim()
{
	if (UNGMechAnimInstance* MechAnim = BoundMechAnim.Get())
	{
		if (MechStepHandle.IsValid())
		{
			MechAnim->OnFootStep.Remove(MechStepHandle);
		}
	}
	BoundMechAnim.Reset();
	MechStepHandle.Reset();
}

void UNGFootstepFeedbackComponent::HandleMechFootStep(const FNGMechStepEvent& Event)
{
	TriggerFootstep(Event.Location, Event.Normal, Event.Forward, Event.RegolithSoftness,
		Event.ImpactStrength, Event.bLeftFoot, Event.bIsPushOff);
}

void UNGFootstepFeedbackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (TryBindMechAnim() || !FeedbackDefinition) return;

	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Character || !Movement) return;

	if (!Movement->IsMovingOnGround())
	{
		bWasAirborne = true;
		LastFallingSpeed = Movement->IsFalling()
			? FMath::Max(LastFallingSpeed, static_cast<float>(FVector::DotProduct(Movement->Velocity, Movement->GetGravityDirection())))
			: 0.f;
		LeftFootState.bArmed = true;
		RightFootState.bArmed = true;
		return;
	}

	const FVector GroundVelocity = Movement->ProjectToGravityFloor(Movement->Velocity);
	const double GroundSpeed = GroundVelocity.Size();
	const float SpeedStrength = static_cast<float>(FMath::Clamp(GroundSpeed / 350.0, 0.45, 1.35));

	if (bWasAirborne)
	{
		bWasAirborne = false;
		const float LandStrength = FMath::Clamp(LastFallingSpeed / 400.f, 0.7f, 1.8f);
		LastFallingSpeed = 0.f;
		UpdateGenericFoot(FeedbackDefinition->LeftFootBoneName, true, LeftFootState, LandStrength);
		UpdateGenericFoot(FeedbackDefinition->RightFootBoneName, false, RightFootState, LandStrength);
		return;
	}

	if (GroundSpeed <= 15.0)
	{
		LeftFootState.bArmed = false;
		RightFootState.bArmed = false;
		return;
	}

	UpdateGenericFoot(FeedbackDefinition->LeftFootBoneName, true, LeftFootState, SpeedStrength);
	UpdateGenericFoot(FeedbackDefinition->RightFootBoneName, false, RightFootState, SpeedStrength);
}

void UNGFootstepFeedbackComponent::UpdateGenericFoot(FName FootBone, bool bLeftFoot, FTrackedFoot& State, float SpeedStrength)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	const UWorld* World = GetWorld();
	if (!Character || !Movement || !Mesh || !World || !FeedbackDefinition || Mesh->GetBoneIndex(FootBone) == INDEX_NONE) return;

	const FVector Up = -Movement->GetGravityDirection();
	const FVector FootLocation = Mesh->GetSocketLocation(FootBone);
	const double TraceAbove = 45.0;
	const double TraceBelow = FMath::Max(55.0, static_cast<double>(FeedbackDefinition->FootLiftHeightThreshold) + 30.0);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(FootstepFeedback), false, Character);
	FCollisionObjectQueryParams SurfaceTypes;
	SurfaceTypes.AddObjectTypesToQuery(ECC_WorldStatic);
	SurfaceTypes.AddObjectTypesToQuery(ECC_WorldDynamic);

	FHitResult Hit;
	if (!World->LineTraceSingleByObjectType(Hit, FootLocation + Up * TraceAbove, FootLocation - Up * TraceBelow, SurfaceTypes, Query)
		|| !Hit.IsValidBlockingHit() || !Movement->IsWalkable(Hit))
	{
		State.bArmed = true;
		return;
	}

	const double HeightAboveGround = FVector::DotProduct(FootLocation - Hit.ImpactPoint, Up);
	if (HeightAboveGround >= FeedbackDefinition->FootLiftHeightThreshold)
	{
		State.bArmed = true;
		return;
	}

	if (State.bArmed && HeightAboveGround <= FeedbackDefinition->FootContactHeightThreshold)
	{
		State.bArmed = false;
		float Softness = 0.f;
		if (const ANGPlayableAsteroid* Asteroid = Cast<ANGPlayableAsteroid>(Hit.GetActor()))
		{
			Softness = Asteroid->SampleSurfaceAt(Hit.ImpactPoint, Hit.ImpactNormal).RegolithSoftness;
		}
		const FVector Forward = FVector::VectorPlaneProject(Character->GetActorForwardVector(), Hit.ImpactNormal).GetSafeNormal();
		TriggerFootstep(Hit.ImpactPoint, Hit.ImpactNormal, Forward, Softness, SpeedStrength, bLeftFoot, false);
	}
}

void UNGFootstepFeedbackComponent::TriggerFootstep(const FVector& Location, const FVector& Normal, const FVector& Forward,
	float RegolithSoftness, float ImpactStrength, bool bLeftFoot, bool bIsPushOff)
{
	UWorld* World = GetWorld();
	if (!World || GetNetMode() == NM_DedicatedServer || !FeedbackDefinition) return;

	FTrackedFoot& FootState = bLeftFoot ? LeftFootState : RightFootState;
	const double Now = World->GetTimeSeconds();
	if (!bIsPushOff && Now - FootState.LastStepTime < FeedbackDefinition->MinStepInterval)
	{
		return;
	}
	if (!bIsPushOff)
	{
		FootState.LastStepTime = Now;
	}

	const FVector SafeNormal = Normal.IsNearlyZero() ? FVector::UpVector : Normal.GetSafeNormal();
	FVector SafeForward = FVector::VectorPlaneProject(Forward, SafeNormal).GetSafeNormal();
	if (SafeForward.IsNearlyZero())
	{
		SafeForward = FRotationMatrix::MakeFromZ(SafeNormal).GetUnitAxis(EAxis::X);
	}

	if (!bIsPushOff && FeedbackDefinition->FootprintDecalMaterial && RegolithSoftness >= FeedbackDefinition->MinSoftnessForDecal)
	{
		const FRotator DecalRot = FRotationMatrix::MakeFromXZ(-SafeNormal, SafeForward).Rotator();
		const float Lifetime = FMath::Max(1.f, FeedbackDefinition->FootprintLifetime);
		if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(
			World, FeedbackDefinition->FootprintDecalMaterial, FeedbackDefinition->FootprintDecalSize, Location, DecalRot, Lifetime))
		{
			const float FadeDuration = FMath::Clamp(FeedbackDefinition->FootprintFadeDuration, 0.1f, Lifetime);
			Decal->SetFadeOut(FMath::Max(0.f, Lifetime - FadeDuration), FadeDuration, false);
			Decal->SetFadeScreenSize(0.002f);
		}
	}

	if (FeedbackDefinition->RegolithDustFX && RegolithSoftness >= FeedbackDefinition->MinSoftnessForDust)
	{
		const FVector DustDir = bIsPushOff ? -SafeForward : SafeForward;
		const FRotator DustRot = FRotationMatrix::MakeFromZX(SafeNormal, DustDir).Rotator();
		const float ScaleFactor = FeedbackDefinition->DustScale
			* FMath::Lerp(0.55f, 1.35f, FMath::Clamp(RegolithSoftness, 0.f, 1.f))
			* FMath::Clamp(ImpactStrength, 0.5f, 1.6f);
		if (UNiagaraComponent* Dust = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World, FeedbackDefinition->RegolithDustFX, Location + SafeNormal * 2.0, DustRot, FVector(ScaleFactor), true, true, ENCPoolMethod::AutoRelease))
		{
			Dust->SetVariableFloat(TEXT("User.Softness"), RegolithSoftness);
			Dust->SetVariableFloat(TEXT("User.ImpactStrength"), ImpactStrength);
		}
	}

	if (!bIsPushOff && FeedbackDefinition->StepSoundVolume > UE_KINDA_SMALL_NUMBER)
	{
		USoundBase* Sound = (RegolithSoftness >= 0.35f && FeedbackDefinition->RegolithStepSound)
			? FeedbackDefinition->RegolithStepSound.Get()
			: FeedbackDefinition->RockStepSound.Get();
		if (Sound)
		{
			const float Volume = FeedbackDefinition->StepSoundVolume * FMath::Clamp(ImpactStrength, 0.5f, 1.3f);
			const float Pitch = FMath::FRandRange(0.92f, 1.08f);
			UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, Volume, Pitch);
		}
	}
}
