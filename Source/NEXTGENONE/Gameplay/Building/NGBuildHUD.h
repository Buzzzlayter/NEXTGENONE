#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/UIWidgetMounterComponent.h"
#include "Input/UIInputHintWidget.h"
#include "NGBuildHUD.generated.h"

class UImage;
class UTextBlock;
class UNGBuildBlockPickerWidget;
class UNGBuildComponent;
class UNGBuildDefinition;
class UNGCharacterInputComponent;
class UCanvasPanelSlot;

/** Active Construction HUD widget showing selected block icon/name, placement state, brush telemetry, and input hints. */
UCLASS(Blueprintable, DisplayName="Build Status Panel")
class NEXTGENONE_API UNGBuildPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetHintDefinitions(const TArray<FUIInputHintEntry>& InBuildHints, TSubclassOf<UUIKeyHintWidget> InHintWidgetClass);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

	UFUNCTION(BlueprintImplementableEvent, Category="Building|UI")
	void OnSelectedBlueprintChanged(const UNGBuildDefinition* NewDefinition);

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UImage> SelectedBlockIcon;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> BlueprintText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> PlacementText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> BrushText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UUIInputHintsWidget> ControlsHints;

private:
	UPROPERTY(Transient) TObjectPtr<UCanvasPanelSlot> PanelSlot;
	TWeakObjectPtr<const UNGBuildDefinition> LastDefinition;
	TArray<FUIInputHintEntry> CustomBuildHints;
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;
	bool bHintsInitialized = false;
	FIntVector4 LastBrush = FIntVector4(-1, -1, -1, -1);
	FIntPoint LastSnap = FIntPoint(-1, -1);
};

/** Mounts the Construction HUD panel and manages the RMB Block Selection Picker overlay/placeholder. */
UCLASS(Blueprintable, EditInlineNew, DisplayName="Construction Panel")
class NEXTGENONE_API UNGBuildHUD : public UUIWidgetMounterComponent
{
	GENERATED_BODY()

public:
	UNGBuildHUD();
	virtual void Enter() override;
	virtual void Exit(FName Event) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Block Picker")
	TSubclassOf<UNGBuildBlockPickerWidget> BlockPickerWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Block Picker")
	FGameplayTag BlockPickerPlaceholderID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Block Picker")
	ELayoutLayer BlockPickerLayer = ELayoutLayer::Popup;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> BuildHints;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> PickerHints;

private:
	UFUNCTION() void PawnChanged(APawn* Previous, APawn* Current);
	UFUNCTION() void RefreshPanel();
	void ToggleBlockPicker();
	void CloseBlockPicker();

	TWeakObjectPtr<APlayerController> BoundController;
	TWeakObjectPtr<UNGBuildComponent> Building;
	TWeakObjectPtr<UNGCharacterInputComponent> CharacterInput;

	UPROPERTY(Transient) TObjectPtr<UNGBuildBlockPickerWidget> BlockPicker;
	UPROPERTY(Transient) TObjectPtr<UUILayoutTemplate> PickerLayout;
};
