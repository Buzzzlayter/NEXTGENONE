#pragma once

#include "Input/NGGameplayInputComponent.h"
#include "Engine/TimerHandle.h"
#include "NGCharacterInputComponent.generated.h"

enum class ENGBuildCamera : uint8;
class UPlayerInputSubsystem;

/** Project input adapter for ALS movement; other actions are routed through GAS. No physical keys or runtime-created input assets. */
UCLASS(ClassGroup=Input, meta=(BlueprintSpawnableComponent))
class NEXTGENONE_API UNGCharacterInputComponent : public UNGGameplayInputComponent
{
	GENERATED_BODY()
public:
	FSimpleMulticastDelegate OnBuildCatalogRequested;
	UPROPERTY(EditAnywhere, Category="Input|Camera", meta=(ClampMin="0")) float StickYawDegreesPerSecond = 180.f;
	UPROPERTY(EditAnywhere, Category="Input|Camera", meta=(ClampMin="0")) float StickPitchDegreesPerSecond = 120.f;
protected:
	virtual void HandleNativeInput_Implementation(FGameplayTag Tag, const FInputActionValue& Value, ETriggerEvent Phase) override;
	virtual void BindInputPolicy() override;
	virtual void UnbindInputPolicy() override;
	virtual void DispatchAbilityPress(UNGAbilitySystemComponent& ASC, FGameplayTag Tag) override;
private:
	TWeakObjectPtr<UPlayerInputSubsystem> LocalInput;
	TSet<FGameplayTag> ActivatedNativeActions;
	FTimerHandle DashInputTimer;
	FTimerHandle BuildRepeatTimer;
	TOptional<ENGBuildCamera> SavedCamera;
	TOptional<ENGBuildCamera> LastForcedCamera;
	TOptional<ENGBuildCamera> PreferredBuildCamera;
	bool bSavedRightShoulder = true;
	float WheelRemainder = 0.f;
	void DispatchDash();
	void CancelPendingDash();
	void StartBuildPlacement();
	void RepeatBuildPlacement();
	void CancelBuildPlacement();
	void RestoreCamera();
	void CycleBuildCamera();
	UFUNCTION() void BuildStateChanged();
	UFUNCTION() void GameplayBlocked(bool bBlocked);
};
