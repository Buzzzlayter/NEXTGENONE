#pragma once

#include "Blueprint/UserWidget.h"
#include "Style/NGUIStyle.h"
#include "NGPlayerMapMarkerWidget.generated.h"

class UBorder;
class UImage;
class UTextBlock;

UCLASS(Blueprintable, BlueprintType, meta = (DisplayName = "NG Player Map Marker"))
class NEXTGENONE_API UNGPlayerMapMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetHeadingDegrees(float InHeadingDegrees);

	UFUNCTION(BlueprintPure, Category = "SolarMap")
	float GetHeadingDegrees() const { return HeadingDegrees; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FText MarkerLabel = FText::FromString(TEXT("ВЫ"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor AccentColor = FLinearColor(0.12f, 0.88f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor PanelFill = FLinearColor(0.005f, 0.013f, 0.029f, 0.94f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float CornerRadius = 7.f;

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "SolarMap|Editor")
	static bool CreateOrUpdateMarkerBlueprint(const FString& AssetPath = TEXT("/Game/Gameplay/UI/Markers/WBP_SolarPlayerMarker"));
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UFUNCTION(BlueprintImplementableEvent, Category = "SolarMap")
	void OnPlayerMarkerUpdated(float InHeadingDegrees, const FText& InLabel);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> ArrowFrame;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UImage> DirectionIcon;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> LabelFrame;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

private:
	void RefreshVisuals();

	float HeadingDegrees = 0.f;
};
