#pragma once

#include "Blueprint/UserWidget.h"
#include "Style/NGUIStyle.h"
#include "NGSolarMapMarkerWidget.generated.h"

class UBackgroundBlur;
class UBorder;
class UButton;
class UImage;
class USizeBox;
class UTextBlock;
class UTexture2D;

UCLASS(Blueprintable, BlueprintType, meta = (DisplayName = "NG Solar Map Marker"))
class NEXTGENONE_API UNGSolarMapMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	DECLARE_DELEGATE_OneParam(FOnMarkerClicked, AActor*);
	FOnMarkerClicked OnMarkerClicked;

	void SetMarkerData(AActor* InTargetActor, const FText& InTitle, const FText& InDetail,
		UTexture2D* InAtlas, int32 InTileIndex, const FLinearColor& InAccentColor,
		bool bInPlayablePort, bool bInCurrentLocation, bool bInSelected, bool bInUseBlur = true);

	AActor* GetTargetActor() const { return TargetActor.Get(); }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float BlurStrength = NGUIStyle::PanelBlurStrength;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float CornerRadius = NGUIStyle::PanelCornerRadius;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NormalFill = FLinearColor(0.010f, 0.011f, 0.015f, 0.66f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor HoverFill = NGUIStyle::CardHoverFill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor SelectedFill = NGUIStyle::CardSelectedFill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NormalBorder = FLinearColor(1.f, 1.f, 1.f, 0.16f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor HoverBorder = NGUIStyle::BorderHover;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor SelectedBorder = NGUIStyle::BorderSelected;

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "SolarMap|Editor")
	static bool CreateOrUpdateMarkerBlueprint(const FString& AssetPath = TEXT("/Game/Gameplay/UI/Markers/WBP_SolarMapMarker"));
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "SolarMap")
	void OnMarkerDataUpdated(const FText& Title, const FText& Detail, FLinearColor Accent,
		bool bPlayablePort, bool bCurrentLocation, bool bSelected);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBackgroundBlur> BlurBackground;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> ClickButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> GlassBorder;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> AccentBar;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> IconFrame;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UImage> MarkerIcon;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailText;

private:
	UFUNCTION()
	void HandleClicked();

	UFUNCTION()
	void HandleHovered();

	UFUNCTION()
	void HandleUnhovered();

	void RefreshVisualState();

	TWeakObjectPtr<AActor> TargetActor;
	FString LastTitle;
	FString LastDetail;
	int32 LastTileIndex = INDEX_NONE;
	FLinearColor AccentColor = NGUIStyle::AccentCelestial;
	bool bInitializedData = false;
	bool bIsPlayablePort = false;
	bool bIsCurrentLocation = false;
	bool bIsSelected = false;
	bool bIsHovered = false;
	bool bUseBlur = true;
};
