#pragma once

#include "Blueprint/UserWidget.h"
#include "Style/NGUIStyle.h"
#include "NGPowerOverlayWidget.generated.h"

class UBorder;
class UTextBlock;

UCLASS(Blueprintable, BlueprintType, PrioritizeCategories = ("Power Overlay", "Style"), meta = (DisplayName = "NG Power Overlay"))
class NEXTGENONE_API UNGPowerOverlayWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NominalColor = NGUIStyle::StatusPositive;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor LowColor = NGUIStyle::AccentWaypoint;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor CriticalColor = NGUIStyle::StatusWarning;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor PanelFill = NGUIStyle::PanelFill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor BorderColor = NGUIStyle::BorderSubtle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float CornerRadius = NGUIStyle::CardCornerRadius;

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "UI|Editor")
	static bool CreateOrUpdateWidgetBlueprint(const FString& AssetPath = TEXT("/Game/Gameplay/UI/HUD/WBP_PowerOverlay"));
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Power Overlay")
	void OnPowerUpdated(float EnergyPercent, float HeatPercent, bool bCharging, bool bOverheated, FLinearColor StatusColor);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> BatteryBorder;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> BatteryText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> WarningBorder;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WarningText;

private:
	float PulseTime = 0.f;
};
