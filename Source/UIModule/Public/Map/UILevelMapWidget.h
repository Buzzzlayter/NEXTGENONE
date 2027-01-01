#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UILevelMapWidget.generated.h"

class AUIMapCapture;
class UCanvasPanel;
class UImage;
class UUIMarkerModel;
class UUIMarkerObserver;
class UUIMarkerWidget;
enum class EUIMarkerSurface : uint8;

DECLARE_MULTICAST_DELEGATE_OneParam(FUIMapPingRequested, const FVector&);

UCLASS(Abstract, Blueprintable, PrioritizeCategories = ("Map"))
class UIMODULE_API UUILevelMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Map")
	void PanMap(FVector2D ViewDelta);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void ZoomMap(double ZoomDelta);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void SetMapBounds(float NewWidth);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void ExpandMapBounds(float DeltaWidth);

	UFUNCTION(BlueprintCallable, Category = "Map")
	void CenterOnPlayer();

	UFUNCTION(BlueprintPure, Category = "Map")
	float GetCurrentMapBounds() const;

	FORCEINLINE const FBox2d& GetVisibleMapUV() const { return MapUVRegion; }
	FORCEINLINE const AUIMapCapture* GetMapSource() const { return MapSource.Get(); }
	FORCEINLINE const UImage* GetMapImage() const { return MapImage.Get(); }

	void RequestMapPingAtCenter();
	FUIMapPingRequested OnMapPingRequested;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map")
	bool bFollowLocalPlayer = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "50000000.0"))
	float MinMapBoundsWidth = 2500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "50000000.0"))
	float DefaultMapBoundsWidth = 22000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "50000000.0"))
	float MaxMapBoundsWidth = 6000000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "1.05", ClampMax = "4.0"))
	float ScrollZoomStep = 1.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "1.0", ClampMax = "60.0"))
	float ZoomInterpSpeed = 16.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map", meta = (ClampMin = "500.0", ClampMax = "20000000.0"))
	float DefaultCaptureDistance = 8000.f;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	void RequestMapPing(const FVector2D& ViewPosition);
	void ZoomMapAt(double ZoomDelta, const FVector2D& ViewAnchor);
	void UpdateMapView();
	void RefreshVisibleMarkers();
	void MountOrUpdateMarker(UUIMarkerModel* Model, EUIMarkerSurface Surface, bool bPresentationChanged);
	void DemountMarker(FGuid Id, EUIMarkerSurface Surface);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> MapImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> MarkerCanvas;

	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Map")
	TObjectPtr<UUIMarkerModel> LocalPingTemplate;

	UPROPERTY(Transient)
	TObjectPtr<UUIMarkerModel> LocalPing;

	TWeakObjectPtr<AUIMapCapture> MapSource;
	TWeakObjectPtr<UUIMarkerObserver> MarkerObserver;
	FBox2d MapUVRegion{ForceInit};
	FVector WorldPanOffset = FVector::ZeroVector;
	FVector2D ZoomAnchorUV = FVector2D::ZeroVector;
	float CurrentBoundsWidth = 22000.f;
	float TargetBoundsWidth = 22000.f;
	uint32 LastCaptureSerial = 0;
	bool bSpawnedTransientCapture = false;

	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<UUIMarkerWidget>> MountedMarkers;
};
