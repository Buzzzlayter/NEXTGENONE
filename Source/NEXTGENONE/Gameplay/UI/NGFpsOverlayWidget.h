#pragma once

#include "Blueprint/UserWidget.h"
#include "Style/NGUIStyle.h"
#include "NGFpsOverlayWidget.generated.h"

class UBorder;
class UTextBlock;

UCLASS(Blueprintable, BlueprintType, PrioritizeCategories = ("FPS Overlay", "Style"), meta = (DisplayName = "NG FPS Overlay"))
class NEXTGENONE_API UNGFpsOverlayWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor GoodColor = NGUIStyle::StatusPositive;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor MediumColor = NGUIStyle::AccentWaypoint;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor LowColor = NGUIStyle::StatusWarning;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor PanelFill = NGUIStyle::PanelFill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor BorderColor = NGUIStyle::BorderSubtle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float CornerRadius = NGUIStyle::CardCornerRadius;

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "UI|Editor")
	static bool CreateOrUpdateWidgetBlueprint(const FString& AssetPath = TEXT("/Game/Gameplay/UI/HUD/WBP_FpsOverlay"));
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "FPS Overlay")
	void OnFpsUpdated(int32 Fps, float FrameMs, FLinearColor StatusColor);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> FrameBorder;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FpsText;

private:
	float SmoothedFrameTime = 1.f / 60.f;
	float RefreshAccum = 0.25f;
	int32 LastDisplayedFps = -1;
};
