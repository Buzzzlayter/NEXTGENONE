#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/UIWidgetMounterComponent.h"
#include "Input/UIInputHintWidget.h"
#include "NGBuildHUD.generated.h"

class UTextBlock;
class UNGBuildComponent;
class UNGBuildDefinition;
class UNGCharacterInputComponent;
class UCanvasPanelSlot;
class UComboBoxString;
class UEditableTextBox;
class UPlayerInputSubsystem;
class UScrollBox;
class UWidgetSwitcher;

UCLASS()
class UNGBuildCatalogButton : public UButton
{
	GENERATED_BODY()

public:
	void Bind(FSimpleDelegate Action);

private:
	UFUNCTION() void Activate();
	FSimpleDelegate ClickAction;
};

UCLASS()
class NEXTGENONE_API UNGBuildPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	void OpenCatalog();
	void RefreshCatalog();
	void CloseCatalog();
	void SetHintDefinitions(const TArray<FUIInputHintEntry>& InBuildHints, const TArray<FUIInputHintEntry>& InCatalogHints,
		TSubclassOf<UUIKeyHintWidget> InHintWidgetClass);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeDestruct() override;

private:
	void BuildCatalog();
	void FocusCatalogEntry(int32 Index);
	void SelectBlueprint(const UNGBuildDefinition* Definition);
	UFUNCTION() void SearchChanged(const FText& SearchText);
	UFUNCTION() void CategoryChanged(FString Category, ESelectInfo::Type Selection);
	UFUNCTION() void CloseClicked();

	UPROPERTY(Transient) TObjectPtr<UTextBlock> BlueprintText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlacementText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BrushText;
	UPROPERTY(Transient) TObjectPtr<UUIInputHintsWidget> ControlsHints;
	UPROPERTY(Transient) TObjectPtr<UUIInputHintsWidget> CatalogHints;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> NoResults;
	UPROPERTY(Transient) TObjectPtr<UCanvasPanelSlot> PanelSlot;
	UPROPERTY(Transient) TObjectPtr<UWidgetSwitcher> Views;
	UPROPERTY(Transient) TObjectPtr<UEditableTextBox> Search;
	UPROPERTY(Transient) TObjectPtr<UComboBoxString> Categories;
	UPROPERTY(Transient) TObjectPtr<UScrollBox> Entries;
	UPROPERTY(Transient) TArray<TObjectPtr<UNGBuildDefinition>> Catalog;

	TWeakObjectPtr<UNGBuildComponent> CatalogSource;
	TWeakObjectPtr<UPlayerInputSubsystem> CatalogInput;
	TArray<FUIInputHintEntry> CustomBuildHints;
	TArray<FUIInputHintEntry> CustomCatalogHints;
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;
	bool bHintsInitialized = false;
	int32 SelectedRow = 0;
	FIntVector4 LastBrush = FIntVector4(-1, -1, -1, -1);
	FIntPoint LastSnap = FIntPoint(-1, -1);
	FGuid CatalogPolicy;
};

UCLASS(EditInlineNew, DisplayName="Construction Panel")
class NEXTGENONE_API UNGBuildHUD : public UUIWidgetMounterComponent
{
	GENERATED_BODY()

public:
	UNGBuildHUD();
	virtual void Enter() override;
	virtual void Exit(FName Event) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> BuildHints;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> CatalogHints;

private:
	UFUNCTION() void PawnChanged(APawn* Previous, APawn* Current);
	UFUNCTION() void RefreshPanel();
	void OpenCatalog();
	TWeakObjectPtr<APlayerController> BoundController;
	TWeakObjectPtr<UNGBuildComponent> Building;
	TWeakObjectPtr<UNGCharacterInputComponent> CharacterInput;
};
