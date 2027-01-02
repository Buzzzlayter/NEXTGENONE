#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "Gameplay/Character/NGMechAnimInstance.h"
#include "NGFootstepFeedbackComponent.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;

UCLASS(BlueprintType)
class NEXTGENONE_API UNGFootstepFeedbackDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Decal")
	TObjectPtr<UMaterialInterface> FootprintDecalMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Decal")
	FVector FootprintDecalSize = FVector(12.0, 14.0, 24.0);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Decal", meta=(ClampMin="1.0", Units="s"))
	float FootprintLifetime = 28.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Decal", meta=(ClampMin="0.1", Units="s"))
	float FootprintFadeDuration = 6.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Decal", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MinSoftnessForDecal = 0.22f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Dust")
	TObjectPtr<UNiagaraSystem> RegolithDustFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Dust", meta=(ClampMin="0.1"))
	float DustScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Dust", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MinSoftnessForDust = 0.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Audio")
	TObjectPtr<USoundBase> RegolithStepSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Audio")
	TObjectPtr<USoundBase> RockStepSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Audio", meta=(ClampMin="0.0", ClampMax="2.0"))
	float StepSoundVolume = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Detection", meta=(ClampMin="0.02", Units="s"))
	float MinStepInterval = 0.14f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Detection")
	FName LeftFootBoneName = TEXT("foot_l");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Detection")
	FName RightFootBoneName = TEXT("foot_r");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Detection", meta=(ClampMin="2.0", Units="cm"))
	float FootContactHeightThreshold = 14.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep|Detection", meta=(ClampMin="4.0", Units="cm"))
	float FootLiftHeightThreshold = 20.f;
};

UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent))
class NEXTGENONE_API UNGFootstepFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UNGFootstepFeedbackComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Footstep")
	TObjectPtr<UNGFootstepFeedbackDefinition> FeedbackDefinition;

	UFUNCTION(BlueprintCallable, Category="Footstep")
	void TriggerFootstep(const FVector& Location, const FVector& Normal, const FVector& Forward,
		float RegolithSoftness, float ImpactStrength = 1.f, bool bLeftFoot = true, bool bIsPushOff = false);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FTrackedFoot
	{
		bool bArmed = false;
		double LastStepTime = -10.0;
	};

	bool TryBindMechAnim();
	void UnbindMechAnim();
	void HandleMechFootStep(const FNGMechStepEvent& Event);
	void UpdateGenericFoot(FName FootBone, bool bLeftFoot, FTrackedFoot& State, float SpeedStrength);

	TWeakObjectPtr<UNGMechAnimInstance> BoundMechAnim;
	FDelegateHandle MechStepHandle;
	FTrackedFoot LeftFootState;
	FTrackedFoot RightFootState;
	bool bWasAirborne = false;
	float LastFallingSpeed = 0.f;
};
