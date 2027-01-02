#pragma once

#include "Blueprint/UserWidget.h"
#include "Style/NGUIStyle.h"
#include "UIActionButtonWidget.generated.h"

class UBackgroundBlur;
class UBorder;
class UButton;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnUIActionButtonClicked);

UCLASS(Blueprintable, BlueprintType, meta = (DisplayName = "UI Base Button"))
class UIMODULE_API UUIActionButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "Button")
	FOnUIActionButtonClicked OnButtonClicked;

	FSimpleDelegate OnClickedNative;

	UFUNCTION(BlueprintCallable, Category = "Button")
	void SetButtonLabel(const FText& InLabel);

	UFUNCTION(BlueprintCallable, Category = "Button")
	void SetAccentStyle(bool bInAccent);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Button")
	FText ButtonLabel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Button")
	bool bAccentStyle = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	bool bUseStyleColors = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float BlurStrength = NGUIStyle::CardBlurStrength;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float CornerRadius = 7.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NormalFill = FLinearColor(0.005f, 0.013f, 0.029f, 0.94f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor HoverFill = NGUIStyle::ButtonHoverFill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor PressedFill = NGUIStyle::ButtonPressedFill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor AccentFill = FLinearColor(0.12f, 0.88f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NormalBorder = NGUIStyle::BorderSubtle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor HoverBorder = NGUIStyle::BorderHover;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor AccentBorder = FLinearColor(0.12f, 0.88f, 1.f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NormalTextColor = NGUIStyle::TextPrimary;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor AccentTextColor = FLinearColor(0.003f, 0.008f, 0.022f, 1.f);

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "UI|Editor")
	static bool CreateOrUpdateButtonBlueprint(const FString& AssetPath = TEXT("/Game/Gameplay/UI/Common/WBP_UIButton"),
		TSubclassOf<UUIActionButtonWidget> ParentClass = nullptr);
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativePreConstruct() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Button")
	void OnButtonStyleUpdated(bool bIsHovered, bool bIsPressed, bool bIsAccent);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBackgroundBlur> BlurBackground;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> ActionButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> ButtonBorder;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ButtonText;

private:
	UFUNCTION() void HandleClicked();
	UFUNCTION() void HandleHovered();
	UFUNCTION() void HandleUnhovered();
	UFUNCTION() void HandlePressed();
	UFUNCTION() void HandleReleased();

	void RefreshVisualState();

	bool bHovered = false;
	bool bPressed = false;
};
