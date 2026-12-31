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
	bool UpdateForPawn(const APawn* Pawn, bool bForceRecapture = false);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void SetMapBounds(float NewOrthoWidth);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void ExpandMapBounds(float DeltaOrthoWidth);

	UFUNCTION(BlueprintPure, Category = "Map")
	float GetMapBounds() const;

	uint32 GetCaptureSerial() const { return CaptureSerial; }
	FVector2D WorldToMapUV(const FVector& Position) const;
	FVector MapUVToWorld(const FVector2D& MapUV) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map")
	bool bFollowLocalPlayer = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "200000.0"))
	float CaptureDistance = 8000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "500000.0"))
	float MapBoundsWidth = 14000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "100.0"))
	float RecaptureMoveThreshold = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "0.5", ClampMax = "1.0"))
	float RecaptureUpDotThreshold = 0.97f;

private:
	void CaptureNow();

	UPROPERTY(VisibleAnywhere, Category = "Map")
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY(EditAnywhere, Category = "Map", meta = (ClampMin = "128", ClampMax = "4096"))
	int32 MapResolution = 1024;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> MapRenderTarget;

	FVector LastCaptureFocus = FVector::ZeroVector;
	FVector LastCaptureUp = FVector::UpVector;
	FVector ReferenceNorth = FVector::ForwardVector;
	float LastCapturedBoundsWidth = 0.f;
	uint32 CaptureSerial = 0;
	bool bHasCapturedOnce = false;
};
