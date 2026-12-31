#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/UIStateWidget.h"
#include "Components/UIWidgetMounterComponent.h"
#include "Engine/DataAsset.h"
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

/** Reusable DataAsset holding a screen's batch of input hints (e.g. Gameplay, Building, Inventory, Settings). */
UCLASS(BlueprintType, DisplayName="Input Hint Set")
class UIMODULE_API UUIInputHintSetDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hints")
	TArray<FUIInputHintEntry> Hints;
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FLinearColor KeyBackgroundKBM = FLinearColor(0.09f, 0.11f, 0.14f, 0.96f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FLinearColor KeyBackgroundGamepad = FLinearColor(0.08f, 0.18f, 0.22f, 0.96f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FLinearColor KeyTextColor = FLinearColor(0.92f, 0.96f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FLinearColor LabelTextColor = FLinearColor(0.76f, 0.84f, 0.9f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style", meta=(ClampMin="6", ClampMax="48"))
	int32 KeyFontSize = 11;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style", meta=(ClampMin="6", ClampMax="48"))
	int32 LabelFontSize = 11;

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
	TObjectPtr<UUIInputHintSetDataAsset> HintSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> Hints;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FLinearColor BackgroundColor = FLinearColor(0.02f, 0.035f, 0.05f, 0.85f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FMargin ContainerPadding = FMargin(10.f, 6.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FVector2D ItemSpacing = FVector2D(12.f, 4.f);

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
	TObjectPtr<UUIInputHintSetDataAsset> HintSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> Hints;
};
