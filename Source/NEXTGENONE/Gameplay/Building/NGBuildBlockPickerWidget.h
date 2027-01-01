#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/UIStateWidget.h"
#include "Input/UIInputHintWidget.h"
#include "NGBuildBlockPickerWidget.generated.h"

class UBorder;
class UButton;
class UEditableTextBox;
class UImage;
class UNGBuildComponent;
class UNGBuildDefinition;
class UPanelWidget;
class UPlayerInputSubsystem;
class UScrollBox;
class UTextBlock;
class UWrapBox;

DECLARE_DELEGATE_OneParam(FNGBuildCardDelegate, const UNGBuildDefinition*);

/** Single building block card displaying a 3D rendered icon (via DynamicItemCapture), name, and category. */
UCLASS(Blueprintable, DisplayName="Build Block Card")
class NEXTGENONE_API UNGBuildBlockCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Building|UI")
	void SetupCard(const UNGBuildDefinition* InDefinition, bool bInSelected);

	UFUNCTION(BlueprintPure, Category="Building|UI")
	const UNGBuildDefinition* GetDefinition() const { return Definition.Get(); }

	FNGBuildCardDelegate OnSelected;
	FNGBuildCardDelegate OnHovered;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FVector2D CardSize = FVector2D(136.f, 156.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FVector2D IconSize = FVector2D(96.f, 96.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FLinearColor NormalColor = FLinearColor(0.014f, 0.014f, 0.017f, 0.54f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style")
	FLinearColor SelectedColor = FLinearColor(0.11f, 0.115f, 0.13f, 0.80f);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;

	UFUNCTION(BlueprintImplementableEvent, Category="Building|UI")
	void OnCardSetup(const UNGBuildDefinition* InDefinition, bool bInSelected);

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UBorder> CardBorder;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UImage> BlockIcon;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> BlockNameText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> CategoryText;

private:
	UFUNCTION() void HandleClicked();
	UFUNCTION() void HandleHovered();
	void ApplyCardVisuals();

	TWeakObjectPtr<const UNGBuildDefinition> Definition;
	bool bSelected = false;
};

/** Helper button for category tabs and quick actions inside the Block Picker. */
UCLASS()
class UNGBuildActionButton : public UButton
{
	GENERATED_BODY()

public:
	void BindAction(FSimpleDelegate InAction);

private:
	UFUNCTION() void HandleClick();
	FSimpleDelegate Action;
};

/**
 * Dedicated, Blueprintable Block Selection Panel opened via Right Mouse Button (RMB) or Catalog action.
 * Combines 3D rendered block cards, category tabs, search, block preview details, R6-style quick actions,
 * and a standalone input hint bar.
 */
UCLASS(Blueprintable, DisplayName="Build Block Picker")
class NEXTGENONE_API UNGBuildBlockPickerWidget : public UUIStateWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Building|UI")
	void OpenPicker(UNGBuildComponent* InBuilding);

	UFUNCTION(BlueprintCallable, Category="Building|UI")
	void ClosePicker();

	UFUNCTION(BlueprintPure, Category="Building|UI")
	bool IsPickerOpen() const { return bIsOpen; }

	UFUNCTION(BlueprintCallable, Category="Building|UI")
	void RefreshPicker();

	void SetHintConfig(const TArray<FUIInputHintEntry>& InCustomHints, TSubclassOf<UUIKeyHintWidget> InHintWidgetClass);

	FSimpleDelegate OnPickerClosed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Picker")
	TSubclassOf<UNGBuildBlockCardWidget> CardWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Picker")
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Picker")
	TArray<FUIInputHintEntry> CustomHints;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

	UFUNCTION(BlueprintImplementableEvent, Category="Building|UI")
	void OnPreviewUpdated(const UNGBuildDefinition* PreviewDefinition);

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UEditableTextBox> SearchBox;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UPanelWidget> CategoryTabsBox;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UPanelWidget> BlocksGrid;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UScrollBox> BlocksScroll;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> EmptyText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UImage> PreviewIcon;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> PreviewNameText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UTextBlock> PreviewDetailsText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UPanelWidget> QuickActionsBox;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UUIInputHintsWidget> PickerHints;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Building|UI")
	TObjectPtr<UButton> CloseButton;

private:
	void RebuildCategories();
	void RebuildCards();
	void RebuildQuickActions();
	void UpdatePreview(const UNGBuildDefinition* Definition);
	void SelectCategory(FString Category);
	void CycleCategory(int32 Delta);
	void SelectBlock(const UNGBuildDefinition* Definition);
	void SetupDefaultHints();

	UFUNCTION() void HandleSearchChanged(const FText& NewText);
	UFUNCTION() void HandleCloseClicked();

	UPROPERTY(Transient) TArray<TObjectPtr<UNGBuildDefinition>> Catalog;
	TArray<FString> CategoryNames;
	FString ActiveCategory;
	TWeakObjectPtr<const UNGBuildDefinition> PendingPreview;
	TWeakObjectPtr<UNGBuildComponent> Building;
	TWeakObjectPtr<UPlayerInputSubsystem> InputSubsystem;
	FGuid PickerPolicy;
	bool bIsOpen = false;
};
