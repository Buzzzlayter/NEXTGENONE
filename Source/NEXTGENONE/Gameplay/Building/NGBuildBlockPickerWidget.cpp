#include "Gameplay/Building/NGBuildBlockPickerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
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
#include "Gameplay/Building/NGBuildPreferences.h"
#include "Gameplay/Building/NGBuildIconRenderer.h"
#include "Input/PlayerInputSubsystem.h"
#include "Style/NGUIStyle.h"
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
		{
			FButtonStyle TransparentStyle = SelectButton->GetStyle();
			FSlateBrush EmptyBrush;
			EmptyBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
			TransparentStyle.Normal = EmptyBrush;
			TransparentStyle.Hovered = NGUIStyle::MakeGlassBrush(NGUIStyle::CardHoverFill, NGUIStyle::BorderHover, NGUIStyle::CardCornerRadius);
			TransparentStyle.Pressed = NGUIStyle::MakeGlassBrush(NGUIStyle::CardSelectedFill, NGUIStyle::BorderSelected, NGUIStyle::CardCornerRadius);
			TransparentStyle.NormalPadding = FMargin(0.f);
			TransparentStyle.PressedPadding = FMargin(0.f);
			SelectButton->SetStyle(TransparentStyle);
			SelectButton->SetBackgroundColor(FLinearColor::White);
		}
		Frame->SetContent(SelectButton);

		CardBorder = WidgetTree->ConstructWidget<UBorder>();
		NGUIStyle::ApplyGlassBorder(CardBorder, NormalColor, NGUIStyle::BorderSubtle, NGUIStyle::CardCornerRadius, NGUIStyle::BorderThickness, FMargin(8.f, 8.f));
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
		BlockNameText->SetFont(NGUIStyle::MakeFont(11, TEXT("Bold")));
		BlockNameText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextPrimary));
		BlockNameText->SetAutoWrapText(true);
		auto* NameSlot = Content->AddChildToVerticalBox(BlockNameText);
		NameSlot->SetHorizontalAlignment(HAlign_Center);

		CategoryText = WidgetTree->ConstructWidget<UTextBlock>();
		CategoryText->SetFont(NGUIStyle::MakeFont(9, TEXT("Regular")));
		CategoryText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextMuted));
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
		NGUIStyle::ApplyGlassBorder(CardBorder, bSelected ? SelectedColor : NormalColor,
			bSelected ? NGUIStyle::BorderSelected : NGUIStyle::BorderSubtle,
			NGUIStyle::CardCornerRadius, NGUIStyle::BorderThickness, FMargin(8.f, 8.f));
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

		auto* BackdropBlur = WidgetTree->ConstructWidget<UBackgroundBlur>();
		BackdropBlur->SetBlurStrength(NGUIStyle::PanelBlurStrength);
		BackdropBlur->SetApplyAlphaToBlur(true);
		auto* BackdropBlurSlot = RootOverlay->AddChildToOverlay(BackdropBlur);
		BackdropBlurSlot->SetHorizontalAlignment(HAlign_Fill);
		BackdropBlurSlot->SetVerticalAlignment(VAlign_Fill);

		auto* Dimmer = WidgetTree->ConstructWidget<UBorder>();
		Dimmer->SetBrushColor(NGUIStyle::BackdropDimFill);
		auto* DimmerSlot = RootOverlay->AddChildToOverlay(Dimmer);
		DimmerSlot->SetHorizontalAlignment(HAlign_Fill);
		DimmerSlot->SetVerticalAlignment(VAlign_Fill);

		auto* PanelSize = WidgetTree->ConstructWidget<USizeBox>();
		PanelSize->SetWidthOverride(920.f);
		PanelSize->SetHeightOverride(580.f);
		auto* PanelSlot = RootOverlay->AddChildToOverlay(PanelSize);
		PanelSlot->SetHorizontalAlignment(HAlign_Center);
		PanelSlot->SetVerticalAlignment(VAlign_Center);

		auto* MainColumn = WidgetTree->ConstructWidget<UVerticalBox>();
		auto* PanelGlass = NGUIStyle::WrapInBlurredGlassPanel(WidgetTree, MainColumn, FMargin(20.f, 16.f),
			NGUIStyle::PanelBlurStrength, NGUIStyle::PanelCornerRadius, NGUIStyle::PanelFill, NGUIStyle::BorderSubtle);
		PanelSize->SetContent(PanelGlass);

		auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
		MainColumn->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(LOCTEXT("PickerTitle", "CONSTRUCTION BLOCKS"));
		Title->SetFont(NGUIStyle::MakeFont(15, TEXT("Bold")));
		Title->SetColorAndOpacity(FSlateColor(NGUIStyle::TextPrimary));
		auto* TitleSlot = Header->AddChildToHorizontalBox(Title);
		TitleSlot->SetVerticalAlignment(VAlign_Center);
		TitleSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));

		SearchBox = WidgetTree->ConstructWidget<UEditableTextBox>();
		SearchBox->SetHintText(LOCTEXT("SearchBlocks", "Search blocks..."));
		NGUIStyle::StyleGlassSearchBox(SearchBox);
		auto* SearchSlot = Header->AddChildToHorizontalBox(SearchBox);
		SearchSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SearchSlot->SetVerticalAlignment(VAlign_Center);
		SearchSlot->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));

		CloseButton = WidgetTree->ConstructWidget<UButton>();
		NGUIStyle::StyleGlassButton(CloseButton, false, NGUIStyle::ButtonCornerRadius, FMargin(14.f, 6.f));
		auto* CloseText = WidgetTree->ConstructWidget<UTextBlock>();
		CloseText->SetText(LOCTEXT("Close", "Close"));
		CloseText->SetFont(NGUIStyle::MakeFont(10, TEXT("Bold")));
		CloseText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextPrimary));
		CloseButton->SetContent(CloseText);
		Header->AddChildToHorizontalBox(CloseButton)->SetVerticalAlignment(VAlign_Center);

		auto* TabsBox = WidgetTree->ConstructWidget<UWrapBox>();
		TabsBox->SetInnerSlotPadding(FVector2D(6.f, 6.f));
		CategoryTabsBox = TabsBox;
		MainColumn->AddChildToVerticalBox(TabsBox)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		auto* BodyRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* BodySlot = MainColumn->AddChildToVerticalBox(BodyRow);
		BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		BlocksScroll = WidgetTree->ConstructWidget<UScrollBox>();
		BlocksScroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
		auto* ScrollSlot = BodyRow->AddChildToHorizontalBox(BlocksScroll);
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ScrollSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));

		auto* GridWrap = WidgetTree->ConstructWidget<UWrapBox>();
		GridWrap->SetInnerSlotPadding(FVector2D(6.f, 6.f));
		BlocksGrid = GridWrap;
		BlocksScroll->AddChild(GridWrap);

		EmptyText = WidgetTree->ConstructWidget<UTextBlock>();
		EmptyText->SetText(LOCTEXT("NoBlocks", "No blocks match this filter"));
		EmptyText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextMuted));
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
		BlocksScroll->AddChild(EmptyText);

		auto* SideSize = WidgetTree->ConstructWidget<USizeBox>();
		SideSize->SetWidthOverride(236.f);
		BodyRow->AddChildToHorizontalBox(SideSize);

		auto* SideBorder = WidgetTree->ConstructWidget<UBorder>();
		NGUIStyle::ApplyGlassBorder(SideBorder, NGUIStyle::SubPanelFill, NGUIStyle::BorderSubtle, NGUIStyle::CardCornerRadius, NGUIStyle::BorderThickness, FMargin(14.f, 12.f));
		SideSize->SetContent(SideBorder);

		auto* SideCol = WidgetTree->ConstructWidget<UVerticalBox>();
		SideBorder->SetContent(SideCol);

		auto* PreviewBox = WidgetTree->ConstructWidget<UBorder>();
		NGUIStyle::ApplyGlassBorder(PreviewBox, NGUIStyle::CardFill, NGUIStyle::BorderSubtle, NGUIStyle::CardCornerRadius, NGUIStyle::BorderThickness, FMargin(6.f));
		auto* PreviewFrame = WidgetTree->ConstructWidget<USizeBox>();
		PreviewFrame->SetWidthOverride(168.f);
		PreviewFrame->SetHeightOverride(168.f);
		PreviewBox->SetContent(PreviewFrame);
		auto* PreviewFrameSlot = SideCol->AddChildToVerticalBox(PreviewBox);
		PreviewFrameSlot->SetHorizontalAlignment(HAlign_Center);
		PreviewFrameSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		PreviewIcon = WidgetTree->ConstructWidget<UImage>();
		PreviewFrame->SetContent(PreviewIcon);

		PreviewNameText = WidgetTree->ConstructWidget<UTextBlock>();
		PreviewNameText->SetFont(NGUIStyle::MakeFont(13, TEXT("Bold")));
		PreviewNameText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextPrimary));
		PreviewNameText->SetAutoWrapText(true);
		SideCol->AddChildToVerticalBox(PreviewNameText)->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));

		PreviewDetailsText = WidgetTree->ConstructWidget<UTextBlock>();
		PreviewDetailsText->SetFont(NGUIStyle::MakeFont(10, TEXT("Regular")));
		PreviewDetailsText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextSecondary));
		PreviewDetailsText->SetAutoWrapText(true);
		auto* DetailsSlot = SideCol->AddChildToVerticalBox(PreviewDetailsText);
		DetailsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DetailsSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		auto* ActionsLabel = WidgetTree->ConstructWidget<UTextBlock>();
		ActionsLabel->SetText(LOCTEXT("QuickActions", "BUILD ACTIONS"));
		ActionsLabel->SetFont(NGUIStyle::MakeFont(10, TEXT("Bold")));
		ActionsLabel->SetColorAndOpacity(FSlateColor(NGUIStyle::TextMuted));
		SideCol->AddChildToVerticalBox(ActionsLabel)->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));

		auto* ActionsWrap = WidgetTree->ConstructWidget<UWrapBox>();
		ActionsWrap->SetInnerSlotPadding(FVector2D(6.f, 6.f));
		QuickActionsBox = ActionsWrap;
		SideCol->AddChildToVerticalBox(ActionsWrap);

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
	ActiveCategory = NGBuildPreferences::Read(GetOwningLocalPlayer(), TEXT("Category"));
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

	UWidget* FocusCard = nullptr;
	if (BlocksGrid)
	{
		for (UWidget* Child : BlocksGrid->GetAllChildren())
		{
			const auto* Card = Cast<UNGBuildBlockCardWidget>(Child);
			if (Card && Card->GetDefinition() == InBuilding->GetSelectedBlueprint())
			{
				FocusCard = Child;
				if (BlocksScroll) BlocksScroll->ScrollWidgetIntoView(Child, false, EDescendantScrollDestination::Center);
				break;
			}
		}
		if (!FocusCard && BlocksGrid->GetChildrenCount()) FocusCard = BlocksGrid->GetChildAt(0);
	}
	if (FocusCard && Input->IsGamepad())
	{
		Input->SetWidgetToFocus(FocusCard);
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
		NGUIStyle::StyleGlassButton(Tab, bActive, NGUIStyle::ButtonCornerRadius, FMargin(12.f, 5.f));
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(FText::FromString(Cat));
		Label->SetFont(NGUIStyle::MakeFont(10, bActive ? TEXT("Bold") : TEXT("Regular")));
		Label->SetColorAndOpacity(FSlateColor(bActive ? NGUIStyle::TextPrimary : NGUIStyle::TextSecondary));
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
		NGUIStyle::StyleGlassButton(Btn, false, NGUIStyle::ButtonCornerRadius, FMargin(10.f, 5.f));
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		Text->SetText(Label);
		Text->SetFont(NGUIStyle::MakeFont(10, TEXT("Regular")));
		Text->SetColorAndOpacity(FSlateColor(NGUIStyle::TextPrimary));
		Btn->SetContent(Text);
		Btn->BindAction(MoveTemp(Callback));
		QuickActionsBox->AddChild(Btn);
	};

	const UNGBuildDefinition* Selected = Source->GetSelectedBlueprint();
	if (Selected && Selected->CanToggleSnap())
	{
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
	}

	AddQuickButton(FText::Format(LOCTEXT("StepBtn", "Step: {0}В°"), Source->GetRotationStep()),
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

	const FText DemolishLabel = Source->IsDemolishMode()
		? LOCTEXT("DemolishModeOffBtn", "Build Mode")
		: LOCTEXT("DemolishModeOnBtn", "Demolish Mode");
	AddQuickButton(DemolishLabel, FSimpleDelegate::CreateWeakLambda(this, [this]()
	{
		if (auto* Comp = Building.Get())
		{
			Comp->ToggleDemolishMode();
			ClosePicker();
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
			const FText Cost = Definition->FormatCostText();
			const bool bAffordable = !Building.IsValid() || Building->CanAffordBlueprint(Definition);
			PreviewDetailsText->SetText(FText::Format(
				LOCTEXT("PreviewDetails", "Category: {0}\nSize: {1} x {2} x {3} cm\nHP: {4}   Weight: {5}   Load: {6}/{7}\nCost: {8}{9}"),
				Definition->Category.IsEmpty() ? LOCTEXT("GeneralCat", "General") : Definition->Category,
				FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y), FMath::RoundToInt(Size.Z),
				FMath::RoundToInt(Definition->MaxHealth),
				FText::AsNumber(Definition->BlockWeight),
				FText::AsNumber(Definition->BlockMaxHorizontalLoad),
				FText::AsNumber(Definition->BlockMaxVerticalLoad),
				Cost.IsEmpty() ? LOCTEXT("FreeCost", "Free") : Cost,
				bAffordable ? FText::GetEmpty() : LOCTEXT("InsufficientCost", " (Not enough)")));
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
	NGBuildPreferences::Remember(GetOwningLocalPlayer(), TEXT("Category"), ActiveCategory);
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
		Source->SetDemolishMode(false);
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
