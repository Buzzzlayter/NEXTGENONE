#include "Gameplay/Building/NGBuildBlockPickerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildIconRenderer.h"
#include "Input/PlayerInputSubsystem.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "NGBuildBlockPicker"

void UNGBuildActionButton::BindAction(FSimpleDelegate InAction)
{
	Action = MoveTemp(InAction);
	OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClick);
}

void UNGBuildActionButton::HandleClick()
{
	Action.ExecuteIfBound();
}

TSharedRef<SWidget> UNGBuildBlockCardWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Frame = WidgetTree->ConstructWidget<USizeBox>();
		Frame->SetWidthOverride(CardSize.X);
		Frame->SetHeightOverride(CardSize.Y);
		WidgetTree->RootWidget = Frame;

		SelectButton = WidgetTree->ConstructWidget<UButton>();
		SelectButton->SetBackgroundColor(FLinearColor::Transparent);
		Frame->SetContent(SelectButton);

		CardBorder = WidgetTree->ConstructWidget<UBorder>();
		CardBorder->SetBrushColor(NormalColor);
		CardBorder->SetPadding(FMargin(8.f, 8.f));
		SelectButton->SetContent(CardBorder);

		auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
		CardBorder->SetContent(Content);

		auto* IconFrame = WidgetTree->ConstructWidget<USizeBox>();
		IconFrame->SetWidthOverride(IconSize.X);
		IconFrame->SetHeightOverride(IconSize.Y);
		auto* IconSlot = Content->AddChildToVerticalBox(IconFrame);
		IconSlot->SetHorizontalAlignment(HAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));

		BlockIcon = WidgetTree->ConstructWidget<UImage>();
		IconFrame->SetContent(BlockIcon);

		BlockNameText = WidgetTree->ConstructWidget<UTextBlock>();
		BlockNameText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11));
		BlockNameText->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.96f, 1.f)));
		BlockNameText->SetAutoWrapText(true);
		auto* NameSlot = Content->AddChildToVerticalBox(BlockNameText);
		NameSlot->SetHorizontalAlignment(HAlign_Center);

		CategoryText = WidgetTree->ConstructWidget<UTextBlock>();
		CategoryText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 9));
		CategoryText->SetColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.74f, 0.82f)));
		auto* CatSlot = Content->AddChildToVerticalBox(CategoryText);
		CatSlot->SetHorizontalAlignment(HAlign_Center);
	}
	return Super::RebuildWidget();
}

void UNGBuildBlockCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SelectButton)
	{
		SelectButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
		SelectButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
	}
	ApplyCardVisuals();
}

void UNGBuildBlockCardWidget::SetupCard(const UNGBuildDefinition* InDefinition, bool bInSelected)
{
	Definition = InDefinition;
	bSelected = bInSelected;
	ApplyCardVisuals();
	OnCardSetup(InDefinition, bInSelected);
}

void UNGBuildBlockCardWidget::ApplyCardVisuals()
{
	const UNGBuildDefinition* Def = Definition.Get();
	if (CardBorder)
	{
		CardBorder->SetBrushColor(bSelected ? SelectedColor : NormalColor);
	}
	if (BlockNameText)
	{
		BlockNameText->SetText(Def ? Def->DisplayName : FText::GetEmpty());
	}
	if (CategoryText)
	{
		CategoryText->SetText(Def ? Def->Category : FText::GetEmpty());
	}
	if (BlockIcon && Def)
	{
		if (UNGBuildIconRenderer* Renderer = UNGBuildIconRenderer::Get(this))
		{
			Renderer->ApplyIconToImage(Def, BlockIcon);
		}
	}
}

void UNGBuildBlockCardWidget::HandleClicked()
{
	if (const UNGBuildDefinition* Def = Definition.Get())
	{
		OnSelected.ExecuteIfBound(Def);
	}
}

void UNGBuildBlockCardWidget::HandleHovered()
{
	if (const UNGBuildDefinition* Def = Definition.Get())
	{
		OnHovered.ExecuteIfBound(Def);
	}
}

TSharedRef<SWidget> UNGBuildBlockPickerWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* RootOverlay = WidgetTree->ConstructWidget<UOverlay>();
		WidgetTree->RootWidget = RootOverlay;

		auto* Dimmer = WidgetTree->ConstructWidget<UBorder>();
		Dimmer->SetBrushColor(FLinearColor(0.01f, 0.02f, 0.03f, 0.58f));
		auto* DimmerSlot = RootOverlay->AddChildToOverlay(Dimmer);
		DimmerSlot->SetHorizontalAlignment(HAlign_Fill);
		DimmerSlot->SetVerticalAlignment(VAlign_Fill);

		auto* PanelSize = WidgetTree->ConstructWidget<USizeBox>();
		PanelSize->SetWidthOverride(920.f);
		PanelSize->SetHeightOverride(580.f);
		auto* PanelSlot = RootOverlay->AddChildToOverlay(PanelSize);
		PanelSlot->SetHorizontalAlignment(HAlign_Center);
		PanelSlot->SetVerticalAlignment(VAlign_Center);

		auto* PanelBorder = WidgetTree->ConstructWidget<UBorder>();
		PanelBorder->SetBrushColor(FLinearColor(0.025f, 0.042f, 0.06f, 0.96f));
		PanelBorder->SetPadding(FMargin(20.f, 16.f));
		PanelSize->SetContent(PanelBorder);

		auto* MainColumn = WidgetTree->ConstructWidget<UVerticalBox>();
		PanelBorder->SetContent(MainColumn);

		// Header row: title + search + close
		auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
		MainColumn->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(LOCTEXT("PickerTitle", "CONSTRUCTION BLOCKS"));
		Title->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 15));
		Title->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.97f, 1.f)));
		auto* TitleSlot = Header->AddChildToHorizontalBox(Title);
		TitleSlot->SetVerticalAlignment(VAlign_Center);
		TitleSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));

		SearchBox = WidgetTree->ConstructWidget<UEditableTextBox>();
		SearchBox->SetHintText(LOCTEXT("SearchBlocks", "Search blocks..."));
		auto* SearchSlot = Header->AddChildToHorizontalBox(SearchBox);
		SearchSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SearchSlot->SetVerticalAlignment(VAlign_Center);
		SearchSlot->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));

		CloseButton = WidgetTree->ConstructWidget<UButton>();
		auto* CloseText = WidgetTree->ConstructWidget<UTextBlock>();
		CloseText->SetText(LOCTEXT("Close", "Close"));
		CloseButton->SetContent(CloseText);
		Header->AddChildToHorizontalBox(CloseButton)->SetVerticalAlignment(VAlign_Center);

		// Category tabs
		auto* TabsBox = WidgetTree->ConstructWidget<UWrapBox>();
		TabsBox->SetInnerSlotPadding(FVector2D(6.f, 4.f));
		CategoryTabsBox = TabsBox;
		MainColumn->AddChildToVerticalBox(TabsBox)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		// Middle split: cards grid (left) + preview & quick actions (right)
		auto* BodyRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* BodySlot = MainColumn->AddChildToVerticalBox(BodyRow);
		BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		BlocksScroll = WidgetTree->ConstructWidget<UScrollBox>();
		BlocksScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
		auto* ScrollSlot = BodyRow->AddChildToHorizontalBox(BlocksScroll);
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ScrollSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));

		auto* GridWrap = WidgetTree->ConstructWidget<UWrapBox>();
		GridWrap->SetInnerSlotPadding(FVector2D(10.f, 10.f));
		BlocksGrid = GridWrap;
		BlocksScroll->AddChild(GridWrap);

		EmptyText = WidgetTree->ConstructWidget<UTextBlock>();
		EmptyText->SetText(LOCTEXT("NoBlocks", "No blocks match this filter"));
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
		BlocksScroll->AddChild(EmptyText);

		// Right sidebar: selected/hovered preview + R6-style quick actions
		auto* SideSize = WidgetTree->ConstructWidget<USizeBox>();
		SideSize->SetWidthOverride(236.f);
		BodyRow->AddChildToHorizontalBox(SideSize);

		auto* SideBorder = WidgetTree->ConstructWidget<UBorder>();
		SideBorder->SetBrushColor(FLinearColor(0.035f, 0.055f, 0.075f, 0.92f));
		SideBorder->SetPadding(FMargin(14.f, 12.f));
		SideSize->SetContent(SideBorder);

		auto* SideCol = WidgetTree->ConstructWidget<UVerticalBox>();
		SideBorder->SetContent(SideCol);

		auto* PreviewFrame = WidgetTree->ConstructWidget<USizeBox>();
		PreviewFrame->SetWidthOverride(168.f);
		PreviewFrame->SetHeightOverride(168.f);
		auto* PreviewFrameSlot = SideCol->AddChildToVerticalBox(PreviewFrame);
		PreviewFrameSlot->SetHorizontalAlignment(HAlign_Center);
		PreviewFrameSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		PreviewIcon = WidgetTree->ConstructWidget<UImage>();
		PreviewFrame->SetContent(PreviewIcon);

		PreviewNameText = WidgetTree->ConstructWidget<UTextBlock>();
		PreviewNameText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 13));
		PreviewNameText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.98f, 1.f)));
		PreviewNameText->SetAutoWrapText(true);
		SideCol->AddChildToVerticalBox(PreviewNameText)->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));

		PreviewDetailsText = WidgetTree->ConstructWidget<UTextBlock>();
		PreviewDetailsText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10));
		PreviewDetailsText->SetColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.80f, 0.88f)));
		PreviewDetailsText->SetAutoWrapText(true);
		auto* DetailsSlot = SideCol->AddChildToVerticalBox(PreviewDetailsText);
		DetailsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DetailsSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		auto* ActionsLabel = WidgetTree->ConstructWidget<UTextBlock>();
		ActionsLabel->SetText(LOCTEXT("QuickActions", "BUILD ACTIONS"));
		ActionsLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 10));
		ActionsLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.55f, 0.72f, 0.82f)));
		SideCol->AddChildToVerticalBox(ActionsLabel)->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));

		auto* ActionsWrap = WidgetTree->ConstructWidget<UWrapBox>();
		ActionsWrap->SetInnerSlotPadding(FVector2D(6.f, 6.f));
		QuickActionsBox = ActionsWrap;
		SideCol->AddChildToVerticalBox(ActionsWrap);

		// Bottom standalone hint bar
		PickerHints = WidgetTree->ConstructWidget<UUIInputHintsWidget>();
		MainColumn->AddChildToVerticalBox(PickerHints)->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}
	return Super::RebuildWidget();
}

void UNGBuildBlockPickerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SearchBox) SearchBox->OnTextChanged.AddUniqueDynamic(this, &ThisClass::HandleSearchChanged);
	if (CloseButton) CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleCloseClicked);
	SetupDefaultHints();
	if (PendingPreview.IsValid())
	{
		UpdatePreview(PendingPreview.Get());
	}
}

void UNGBuildBlockPickerWidget::NativeDestruct()
{
	ClosePicker();
	Super::NativeDestruct();
}

void UNGBuildBlockPickerWidget::SetHintConfig(const TArray<FUIInputHintEntry>& InCustomHints,
	TSubclassOf<UUIKeyHintWidget> InHintWidgetClass)
{
	CustomHints = InCustomHints;
	HintWidgetClass = InHintWidgetClass;
	SetupDefaultHints();
}

void UNGBuildBlockPickerWidget::SetupDefaultHints()
{
	if (!PickerHints) return;
	if (HintWidgetClass) PickerHints->SetHintWidgetClass(HintWidgetClass);

	if (!CustomHints.IsEmpty())
	{
		PickerHints->SetHints(CustomHints);
		return;
	}

	auto MakeHint = [](const FKey& KBM, const FKey& Pad, const FText& Label)
	{
		FUIInputHintEntry Entry;
		Entry.KeyboardFallbackKey = KBM;
		Entry.GamepadFallbackKey = Pad;
		Entry.Label = Label;
		Entry.bHideIfUnbound = true;
		return Entry;
	};

	TArray<FUIInputHintEntry> Defaults;
	Defaults.Add(MakeHint(EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Bottom, LOCTEXT("HintSelect", "Select")));
	Defaults.Add(MakeHint(EKeys::RightMouseButton, EKeys::Gamepad_FaceButton_Right, LOCTEXT("HintClose", "Close")));
	Defaults.Add(MakeHint(EKeys::Q, EKeys::Gamepad_LeftShoulder, LOCTEXT("HintPrevCat", "Prev Category")));
	Defaults.Add(MakeHint(EKeys::E, EKeys::Gamepad_RightShoulder, LOCTEXT("HintNextCat", "Next Category")));
	Defaults.Add(MakeHint(EKeys::Escape, FKey(), LOCTEXT("HintCancel", "Cancel")));
	PickerHints->SetHints(Defaults);
}

void UNGBuildBlockPickerWidget::OpenPicker(UNGBuildComponent* InBuilding)
{
	if (!InBuilding || !InBuilding->IsBuilding()) return;
	auto* Input = UPlayerInputSubsystem::GetInputSubsystem(this);
	if (!Input) return;

	Building = InBuilding;
	InputSubsystem = Input;
	bIsOpen = true;
	SetVisibility(ESlateVisibility::Visible);

	if (SearchBox) SearchBox->SetText(FText::GetEmpty());
	RefreshPicker();

	FPlayerInputPolicy Policy;
	Policy.bBlockGameplay = true;
	Policy.InputMode = EInputMode::UI;
	Policy.bSetCursorMode = true;
	Policy.CursorMode = EGamepadCursorMode::Grid;
	if (PickerPolicy.IsValid()) Input->ReleaseInputPolicy(PickerPolicy);
	PickerPolicy = Input->AcquireInputPolicy(this, Policy);

	if (BlocksGrid && BlocksGrid->GetChildrenCount() > 0 && Input->IsGamepad())
	{
		Input->SetWidgetToFocus(BlocksGrid->GetChildAt(0));
	}
	else if (SearchBox)
	{
		Input->SetWidgetToFocus(SearchBox);
	}
}

void UNGBuildBlockPickerWidget::ClosePicker()
{
	if (!bIsOpen) return;
	bIsOpen = false;
	if (auto* Input = InputSubsystem.Get())
	{
		if (PickerPolicy.IsValid()) Input->ReleaseInputPolicy(PickerPolicy);
	}
	PickerPolicy.Invalidate();
	InputSubsystem.Reset();
	SetVisibility(ESlateVisibility::Collapsed);
	OnPickerClosed.ExecuteIfBound();
}

void UNGBuildBlockPickerWidget::RefreshPicker()
{
	UNGBuildComponent* Source = Building.Get();
	if (!Source) return;

	Catalog = TArray<TObjectPtr<UNGBuildDefinition>>(Source->GetAvailableBlueprints());
	RebuildCategories();
	RebuildCards();
	RebuildQuickActions();
	UpdatePreview(Source->GetSelectedBlueprint());
}

void UNGBuildBlockPickerWidget::RebuildCategories()
{
	CategoryNames.Reset();
	const FString AllLabel = LOCTEXT("AllCategory", "All").ToString();
	CategoryNames.Add(AllLabel);

	TArray<FString> Unique;
	for (const UNGBuildDefinition* Def : Catalog)
	{
		if (Def && !Def->Category.IsEmpty())
		{
			Unique.AddUnique(Def->Category.ToString());
		}
	}
	Unique.Sort();
	CategoryNames.Append(Unique);

	if (ActiveCategory.IsEmpty() || !CategoryNames.Contains(ActiveCategory))
	{
		ActiveCategory = AllLabel;
	}

	if (!CategoryTabsBox) return;
	CategoryTabsBox->ClearChildren();

	for (const FString& Cat : CategoryNames)
	{
		auto* Tab = WidgetTree->ConstructWidget<UNGBuildActionButton>();
		const bool bActive = (Cat == ActiveCategory);
		Tab->SetBackgroundColor(bActive ? FLinearColor(0.14f, 0.36f, 0.42f, 1.f) : FLinearColor(0.07f, 0.10f, 0.14f, 0.95f));
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(FText::FromString(Cat));
		Label->SetFont(FCoreStyle::GetDefaultFontStyle(bActive ? TEXT("Bold") : TEXT("Regular"), 10));
		Tab->SetContent(Label);
		Tab->BindAction(FSimpleDelegate::CreateUObject(this, &ThisClass::SelectCategory, Cat));
		CategoryTabsBox->AddChild(Tab);
	}
}

void UNGBuildBlockPickerWidget::RebuildCards()
{
	if (!BlocksGrid) return;
	BlocksGrid->ClearChildren();

	const UNGBuildComponent* Source = Building.Get();
	const UNGBuildDefinition* Selected = Source ? Source->GetSelectedBlueprint() : nullptr;
	const FString AllLabel = LOCTEXT("AllCategory", "All").ToString();
	const FString Query = SearchBox ? SearchBox->GetText().ToString().TrimStartAndEnd() : FString();

	UClass* CardClass = CardWidgetClass ? CardWidgetClass.Get() : UNGBuildBlockCardWidget::StaticClass();
	int32 Shown = 0;

	for (const UNGBuildDefinition* Def : Catalog)
	{
		if (!Def) continue;
		if (ActiveCategory != AllLabel && Def->Category.ToString() != ActiveCategory) continue;
		if (!Query.IsEmpty()
			&& !Def->DisplayName.ToString().Contains(Query, ESearchCase::IgnoreCase)
			&& !Def->Category.ToString().Contains(Query, ESearchCase::IgnoreCase))
		{
			continue;
		}

		auto* Card = CreateWidget<UNGBuildBlockCardWidget>(this, CardClass);
		if (!Card) continue;
		Card->SetupCard(Def, Def == Selected);
		Card->OnSelected.BindUObject(this, &ThisClass::SelectBlock);
		Card->OnHovered.BindUObject(this, &ThisClass::UpdatePreview);
		if (UPanelSlot* PanelSlot = BlocksGrid->AddChild(Card))
		{
			if (auto* WrapSlot = Cast<UWrapBoxSlot>(PanelSlot))
			{
				WrapSlot->SetVerticalAlignment(VAlign_Top);
			}
		}
		++Shown;
	}

	if (EmptyText)
	{
		EmptyText->SetVisibility(Shown > 0 ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UNGBuildBlockPickerWidget::RebuildQuickActions()
{
	if (!QuickActionsBox) return;
	QuickActionsBox->ClearChildren();

	UNGBuildComponent* Source = Building.Get();
	if (!Source) return;

	auto AddQuickButton = [this](const FText& Label, FSimpleDelegate Callback)
	{
		auto* Btn = WidgetTree->ConstructWidget<UNGBuildActionButton>();
		Btn->SetBackgroundColor(FLinearColor(0.08f, 0.13f, 0.18f, 0.96f));
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		Text->SetText(Label);
		Text->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10));
		Btn->SetContent(Text);
		Btn->BindAction(MoveTemp(Callback));
		QuickActionsBox->AddChild(Btn);
	};

	const FText SnapLabel = Source->IsSnappingEnabled()
		? LOCTEXT("SnapOnBtn", "Snap: ON")
		: LOCTEXT("SnapOffBtn", "Snap: OFF");
	AddQuickButton(SnapLabel, FSimpleDelegate::CreateWeakLambda(this, [this]()
	{
		if (auto* Comp = Building.Get())
		{
			Comp->ToggleSnapping();
			RebuildQuickActions();
		}
	}));

	AddQuickButton(FText::Format(LOCTEXT("StepBtn", "Step: {0}°"), Source->GetRotationStep()),
		FSimpleDelegate::CreateWeakLambda(this, [this]()
		{
			if (auto* Comp = Building.Get())
			{
				Comp->CycleRotationStep();
				RebuildQuickActions();
			}
		}));

	AddQuickButton(LOCTEXT("UndoBtn", "Undo"), FSimpleDelegate::CreateWeakLambda(this, [this]()
	{
		if (auto* Comp = Building.Get()) Comp->Execute(ENGBuildAction::Undo);
	}));

	AddQuickButton(LOCTEXT("DemolishBtn", "Demolish"), FSimpleDelegate::CreateWeakLambda(this, [this]()
	{
		if (auto* Comp = Building.Get())
		{
			ClosePicker();
			Comp->RequestDemolish();
		}
	}));
}

void UNGBuildBlockPickerWidget::UpdatePreview(const UNGBuildDefinition* Definition)
{
	PendingPreview = Definition;
	if (PreviewNameText)
	{
		PreviewNameText->SetText(Definition ? Definition->DisplayName : LOCTEXT("NoSelection", "Select a block"));
	}
	if (PreviewDetailsText)
	{
		if (Definition)
		{
			const FBox Bounds = Definition->GetBounds();
			const FVector Size = Bounds.IsValid ? Bounds.GetSize() : FVector::ZeroVector;
			PreviewDetailsText->SetText(FText::Format(
				LOCTEXT("PreviewDetails", "Category: {0}\nSize: {1} x {2} x {3} cm\nWeight: {4}   Max Load: {5}/{6}"),
				Definition->Category.IsEmpty() ? LOCTEXT("GeneralCat", "General") : Definition->Category,
				FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y), FMath::RoundToInt(Size.Z),
				FText::AsNumber(Definition->BlockWeight),
				FText::AsNumber(Definition->BlockMaxHorizontalLoad),
				FText::AsNumber(Definition->BlockMaxVerticalLoad)));
		}
		else
		{
			PreviewDetailsText->SetText(FText::GetEmpty());
		}
	}
	if (PreviewIcon && Definition)
	{
		if (UNGBuildIconRenderer* Renderer = UNGBuildIconRenderer::Get(this))
		{
			Renderer->ApplyIconToImage(Definition, PreviewIcon);
		}
	}
	OnPreviewUpdated(Definition);
}

void UNGBuildBlockPickerWidget::SelectCategory(FString Category)
{
	ActiveCategory = Category;
	RebuildCategories();
	RebuildCards();
}

void UNGBuildBlockPickerWidget::CycleCategory(int32 Delta)
{
	if (CategoryNames.IsEmpty()) return;
	const int32 Current = FMath::Max(0, CategoryNames.IndexOfByKey(ActiveCategory));
	const int32 Next = (Current + CategoryNames.Num() + Delta) % CategoryNames.Num();
	SelectCategory(CategoryNames[Next]);
}

void UNGBuildBlockPickerWidget::SelectBlock(const UNGBuildDefinition* Definition)
{
	if (auto* Source = Building.Get(); Source && Definition)
	{
		Source->ChooseBlueprint(Definition);
	}
	ClosePicker();
}

void UNGBuildBlockPickerWidget::HandleSearchChanged(const FText&)
{
	RebuildCards();
}

void UNGBuildBlockPickerWidget::HandleCloseClicked()
{
	ClosePicker();
}

FReply UNGBuildBlockPickerWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		ClosePicker();
		return FReply::Handled();
	}
	if (Key == EKeys::Gamepad_LeftShoulder || (Key == EKeys::Q && (!SearchBox || !SearchBox->HasKeyboardFocus())))
	{
		CycleCategory(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Gamepad_RightShoulder || (Key == EKeys::E && (!SearchBox || !SearchBox->HasKeyboardFocus())))
	{
		CycleCategory(1);
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply UNGBuildBlockPickerWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::RightMouseButton)
	{
		ClosePicker();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

#undef LOCTEXT_NAMESPACE
