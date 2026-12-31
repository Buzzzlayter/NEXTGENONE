#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/UIStateWidget.h"
#include "Components/UIWidgetMounterComponent.h"
#include "Input/InputData.h"
#include "InputCoreTypes.h"
#include "UIInputHintWidget.generated.h"

class UBorder;
class UInputAction;
class UPanelWidget;
class UTextBlock;
class UWrapBox;

/** Single input hint definition: resolves keys from InputAction(s) or fallback keys. */
USTRUCT(BlueprintType)
struct UIMODULE_API FUIInputHintEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	TObjectPtr<const UInputAction> Action = nullptr;

	/** Optional modifier action (e.g. LT + Action). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	TObjectPtr<const UInputAction> ModifierAction = nullptr;

	/** Optional paired action shown as "Key1 / Key2" (e.g. Q / E). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	TObjectPtr<const UInputAction> SecondaryAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	FKey KeyboardFallbackKey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	FKey GamepadFallbackKey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	bool bHideIfUnbound = false;
};

/** Universal keycap hint widget that tracks active input device (KBM vs Gamepad) and key rebinds. */
UCLASS(Blueprintable, DisplayName="Key Hint")
class UIMODULE_API UUIKeyHintWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Hint")
	void SetHint(const FUIInputHintEntry& InHint);

	UFUNCTION(BlueprintCallable, Category="Hint")
	void SetInputAction(const UInputAction* InAction, FText InLabel = FText());

	UFUNCTION(BlueprintCallable, Category="Hint")
	void SetKey(FKey InKey, FText InLabel = FText());

	UFUNCTION(BlueprintCallable, Category="Hint")
	void SetDeviceKeys(FKey InKeyboardKey, FKey InGamepadKey, FText InLabel = FText());

	UFUNCTION(BlueprintCallable, Category="Hint")
	void SetCustomKeyText(FText InKeyText, FText InLabel = FText());

	UFUNCTION(BlueprintCallable, Category="Hint")
	void RefreshHint();

	UFUNCTION(BlueprintPure, Category="Hint")
	static FText FormatKeyLabel(const FKey& Key);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION(BlueprintImplementableEvent, Category="Hint")
	void OnHintUpdated(FKey ResolvedKey, const FText& KeyLabel, bool bIsGamepad);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint")
	FUIInputHintEntry Hint;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Hint")
	TObjectPtr<UBorder> KeyBorder;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Hint")
	TObjectPtr<UTextBlock> KeyText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Hint")
	TObjectPtr<UTextBlock> ActionLabel;

private:
	FKey ResolveActionKey(const UInputAction* Action, const FKey& Fallback, bool bGamepad) const;
	void BindInputDelegates();
	void UnbindInputDelegates();

	UFUNCTION()
	void HandleInputTypeChanged(EInputType NewInputType);

	UFUNCTION()
	void HandleControlMappingsRebuilt();

	bool bUseDirectKey = false;
	bool bUseCustomText = false;
	FKey DirectKeyboardKey;
	FKey DirectGamepadKey;
	FText CustomKeyText;
};

/** Container widget that renders a batch of FUIInputHintEntry items using a configurable key hint widget class. */
UCLASS(Blueprintable, DisplayName="Input Hints Bar")
class UIMODULE_API UUIInputHintsWidget : public UUIStateWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Hints")
	void SetHints(const TArray<FUIInputHintEntry>& InHints);

	UFUNCTION(BlueprintCallable, Category="Hints")
	void SetHintWidgetClass(TSubclassOf<UUIKeyHintWidget> InHintWidgetClass);

	UFUNCTION(BlueprintCallable, Category="Hints")
	void RefreshHints();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> Hints;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Hints")
	TObjectPtr<UPanelWidget> HintsContainer;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Hints")
	TObjectPtr<UBorder> BackgroundBorder;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWrapBox> FallbackWrapBox;
};

/** Mounts a Blueprint UUIInputHintsWidget and pushes a configured batch of input hints to it. */
UCLASS(Blueprintable, EditInlineNew, DisplayName="Input Hints Mounter")
class UIMODULE_API UUIInputHintsMounterComponent : public UUIWidgetMounterComponent
{
	GENERATED_BODY()

public:
	UUIInputHintsMounterComponent();
	virtual void Enter() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> Hints;
};
