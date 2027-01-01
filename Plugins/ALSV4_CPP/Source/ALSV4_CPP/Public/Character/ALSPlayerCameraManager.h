// Copyright:       Copyright (C) 2022 Doğa Can Yanıkoğlu
// Source Code:     https://github.com/dyanikoglu/ALS-Community

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "ALSPlayerCameraManager.generated.h"

// forward declarations
class UALSDebugComponent;
class AALSBaseCharacter;
class UCurveVector;

/**
 * Player camera manager class
 */
UCLASS(Blueprintable, BlueprintType)
class ALSV4_CPP_API AALSPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AALSPlayerCameraManager();

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	void OnPossess(AALSBaseCharacter* NewCharacter);

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	float GetCameraBehaviorParam(FName CurveName) const;

	void AddCameraZoomInput(float WheelDelta);
	void ResetCameraZoom();
	float GetTargetCameraZoomOffset() const { return TargetCameraZoomOffset; }
	float GetCurrentCameraZoomOffset() const { return CurrentCameraZoomOffset; }

	/** Implemented debug logic in BP */
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "ALS|Camera")
	void DrawDebugTargets(FVector PivotTargetLocation);

protected:
	virtual void UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	static FVector CalculateAxisIndependentLag(
		FVector CurrentLocation, FVector TargetLocation, FRotator CameraRotation, FVector LagSpeeds, float DeltaTime);

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	bool CustomCameraBehavior(float DeltaTime, FVector& Location, FRotator& Rotation, float& FOV);

public:
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "ALS|Camera")
	TObjectPtr<AALSBaseCharacter> ControlledCharacter = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "ALS|Camera")
	TObjectPtr<USkeletalMeshComponent> CameraBehavior = nullptr;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ALS|Camera")
	FVector RootLocation;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ALS|Camera")
	FTransform SmoothedPivotTarget;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ALS|Camera")
	FVector PivotLocation;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ALS|Camera")
	FVector TargetCameraLocation;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ALS|Camera")
	FRotator TargetCameraRotation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ALS|Camera")
	FRotator DebugViewRotation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ALS|Camera")
	FVector DebugViewOffset;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Aim", meta = (ClampMin = "0", Units = "cm"))
	float AimZoomDistance = 80.f;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Aim", meta = (ClampMin = "0.01", Units = "s"))
	float AimZoomInDuration = 0.22f;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Aim", meta = (ClampMin = "0.01", Units = "s"))
	float AimZoomOutDuration = 0.26f;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Aim", meta = (ToolTip = "Optional camera-local offset in centimeters sampled over normalized zoom progress. X is forward, Y is toward the active shoulder, Z is up."))
	TObjectPtr<UCurveVector> AimZoomOffsetCurve;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Zoom", meta = (ClampMin = "1", Units = "cm", DisplayPriority = "1"))
	float CameraZoomStep = 80.f;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Zoom", meta = (ClampMax = "0", Units = "cm", DisplayPriority = "2"))
	float CameraZoomMinOffset = -200.f;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Zoom", meta = (ClampMin = "0", Units = "cm", DisplayPriority = "3"))
	float CameraZoomMaxOffset = 140.f;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Zoom", meta = (ClampMin = "0.1", DisplayPriority = "4"))
	float CameraZoomInterpSpeed = 12.f;

	UPROPERTY(EditDefaultsOnly, Category = "ALS|Camera|Zoom", meta = (ClampMin = "10", Units = "cm", DisplayPriority = "5"))
	float CameraZoomMinPivotDistance = 75.f;

private:
	float AimZoomProgress = 0.f;
	float TargetCameraZoomOffset = 0.f;
	float CurrentCameraZoomOffset = 0.f;

	UPROPERTY()
	TObjectPtr<UALSDebugComponent> ALSDebugComponent = nullptr;
};
