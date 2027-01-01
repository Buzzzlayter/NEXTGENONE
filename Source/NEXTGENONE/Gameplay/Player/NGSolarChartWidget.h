#pragma once

#include "Blueprint/UserWidget.h"
#include "NGSolarChartWidget.generated.h"

class ANextgenonePlayerController;
class UButton;
class UCanvasPanel;
class UNGSolarMapMarkerWidget;
class UTextBlock;
class UTexture2D;
class UUILevelMapWidget;
class UVerticalBox;
class UWidget;

UCLASS(NotBlueprintable)
class NEXTGENONE_API UNGSolarChartWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitializeChart(ANextgenonePlayerController* InController, UUILevelMapWidget* InMap);

	bool IsTeleportMenuOpen() const { return bMenuOpen; }
	AActor* GetSelectedTarget() const { return SelectedTarget.Get(); }
	ANextgenonePlayerController* GetOwnerController() const { return Controller.Get(); }
	UUILevelMapWidget* GetLevelMap() const { return MapWidget.Get(); }
	TOptional<FVector2D> ProjectWorldToLocal(const FGeometry& Geo, const FVector& WorldPosition) const;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override { return Super::RebuildWidget(); }
	virtual void NativeConstruct() override { Super::NativeConstruct(); }
	virtual void NativeDestruct() override { Super::NativeDestruct(); }
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override { Super::NativeTick(MyGeometry, InDeltaTime); }

private:
	struct FMapBody
	{
		TWeakObjectPtr<AActor> Actor;
		FString Label;
		int32 Tile = 6;
		bool bPort = false;
	};

	UFUNCTION()
	void HandleToggleTeleports() {}

	UFUNCTION()
	void HandleViewSystem() {}

	UFUNCTION()
	void HandleViewSector() {}

	UFUNCTION()
	void HandleViewPlayer() {}

	UFUNCTION()
	void HandleJumpClicked() {}

	void HandleMarkerSelected(AActor* TargetActor);
	void HandleJumpFinished(bool bLanded);

	void RefreshBodies();
	void UpdateMarkersLayout(const FGeometry& MyGeometry);
	void RefreshTeleportDrawer();
	bool IsHere(const AActor* Port) const;
	TSubclassOf<UNGSolarMapMarkerWidget> ResolveMarkerClass();

	TWeakObjectPtr<ANextgenonePlayerController> Controller;
	TWeakObjectPtr<UUILevelMapWidget> MapWidget;
	FDelegateHandle JumpResultHandle;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> AtlasTexture;

	UPROPERTY(Transient)
	TSubclassOf<UNGSolarMapMarkerWidget> MarkerWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> MarkerCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> TeleportDrawerRoot;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> TeleportRowsBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> TeleportToggleButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SystemViewButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SectorViewButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PlayerViewButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> JumpActionButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> JumpButtonLabel;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNGSolarMapMarkerWidget>> MapMarkerPool;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNGSolarMapMarkerWidget>> DrawerRowPool;

	TArray<FMapBody> Planets;
	TArray<FMapBody> Ports;
	TWeakObjectPtr<AActor> SelectedTarget;
	double NextRefreshTime = 0.0;
	bool bPendingJump = false;
	bool bMenuOpen = false;
	FString StatusMessage = TEXT("Выберите астероид");
};
