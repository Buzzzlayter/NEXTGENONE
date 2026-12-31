#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UIMapCapture.generated.h"

class APawn;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS(PrioritizeCategories = ("Map"))
class UIMODULE_API AUIMapCapture : public AActor
{
	GENERATED_BODY()

public:
	AUIMapCapture();
	UTextureRenderTarget2D* GetOrCaptureMap();
	bool UpdateForPawn(const APawn* Pawn, const FVector& WorldPanOffset = FVector::ZeroVector, bool bForceRecapture = false);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void SetMapBounds(float NewOrthoWidth);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void ExpandMapBounds(float DeltaOrthoWidth);

	UFUNCTION(BlueprintPure, Category = "Map")
	float GetMapBounds() const;

	FVector GetCameraRightVector() const;
	FVector GetCameraUpVector() const;
	uint32 GetCaptureSerial() const { return CaptureSerial; }
	FVector2D WorldToMapUV(const FVector& Position) const;
	FVector MapUVToWorld(const FVector2D& MapUV) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map")
	bool bFollowLocalPlayer = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "50000000.0"))
	float MinMapBoundsWidth = 2500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "50000000.0"))
	float MaxMapBoundsWidth = 6000000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "20000000.0"))
	float CaptureDistance = 8000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "50000000.0"))
	float MapBoundsWidth = 22000.f;

	/** Width range over which camera smoothly transitions from local asteroid normal to solar ecliptic top-down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "1000.0"))
	float SolarBlendStartWidth = 120000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "1000.0"))
	float SolarBlendEndWidth = 360000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "100.0"))
	float RecaptureMoveThreshold = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float RecaptureUpDotThreshold = 0.985f;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FCapturedProjection
	{
		FVector CamLocation = FVector::ZeroVector;
		FVector CamRight = FVector::RightVector;
		FVector CamUp = FVector::ForwardVector;
		FVector CamForward = FVector::DownVector;
		FVector Focus = FVector::ZeroVector;
		float OrthoWidth = 22000.f;
		bool bValid = false;
	};

	struct FMapCaptureBufferState
	{
		bool bPending = false;
		uint64 PendingCaptureFrame = 0;
		FCapturedProjection DisplayedProj;
		FCapturedProjection PendingProj;
	};

	FMapCaptureBufferState State;

	void CaptureNow();
	float GetEffectiveCaptureDistance() const;

	UPROPERTY(VisibleAnywhere, Category = "Map")
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY(EditAnywhere, Category = "Map", meta = (ClampMin = "128", ClampMax = "4096"))
	int32 MapResolution = 1024;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> MapRenderTarget;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> BackBuffer;

	FVector LastCaptureFocus = FVector::ZeroVector;
	FVector LastCaptureUp = FVector::UpVector;
	FVector ReferenceNorth = FVector::ForwardVector;
	float LastCapturedBoundsWidth = 0.f;
	uint32 CaptureSerial = 0;
	bool bHasCapturedOnce = false;
};
