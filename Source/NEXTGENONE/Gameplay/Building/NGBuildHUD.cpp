#include "Gameplay/Building/NGBuildHUD.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Input/PlayerInputSubsystem.h"

#define LOCTEXT_NAMESPACE "NGBuildHUD"

void UNGBuildCatalogButton::Bind(FSimpleDelegate Action)
{
	ClickAction = MoveTemp(Action);
	OnClicked.AddUniqueDynamic(this, &ThisClass::Activate);
}

void UNGBuildCatalogButton::Activate()
{
	ClickAction.ExecuteIfBound();
}

TSharedRef<SWidget> UNGBuildPanel::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto* Border = WidgetTree->ConstructWidget<UBorder>();
		Border->SetBrushColor(FLinearColor(.025f, .045f, .06f, .94f));
		Border->SetPadding(FMargin(18.f, 14.f));
		Views = WidgetTree->ConstructWidget<UWidgetSwitcher>();
		PanelSlot = Canvas->AddChildToCanvas(Views);
		PanelSlot->SetAnchors(FAnchors(.5f, .5f));
		PanelSlot->SetAlignment(FVector2D(.5f, 0.f));
		PanelSlot->SetPosition(FVector2D(0.f, 42.f));
		PanelSlot->SetAutoSize(true);
		Views->AddChild(Border);
		Border->SetVisibility(ESlateVisibility::HitTestInvisible);
		auto* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
		Border->SetContent(Rows);
		auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(LOCTEXT("Title", "Construction"));
		Rows->AddChildToVerticalBox(Title);
		BlueprintText = WidgetTree->ConstructWidget<UTextBlock>();
		Rows->AddChildToVerticalBox(BlueprintText)->SetPadding(FMargin(0.f, 10.f, 0.f, 3.f));
		PlacementText = WidgetTree->ConstructWidget<UTextBlock>();
		Rows->AddChildToVerticalBox(PlacementText);
		auto* Controls = WidgetTree->ConstructWidget<UTextBlock>();
		Controls->SetText(LOCTEXT("Controls", "G  Block catalog     F  Next block     R  Rotate\nLeft mouse  Place     X  Demolish     Z  Undo     B  Close"));
		Rows->AddChildToVerticalBox(Controls)->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
		Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		BuildCatalog();
	}
	return Super::RebuildWidget();
}

void UNGBuildPanel::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const auto* Pawn = Cast<ANextgenoneCharacter>(GetOwningPlayerPawn());
	if (!Pawn || !BlueprintText || !PlacementText) return;
	const auto* Definition = Pawn->Building->GetSelectedBlueprint();
	BlueprintText->SetText(Definition ? Definition->DisplayName : LOCTEXT("NoBlueprint", "No blueprints in inventory"));
	const bool bCanPlace = Pawn->Building->HasValidPlacement();
	PlacementText->SetColorAndOpacity(FSlateColor(bCanPlace ? FLinearColor(.35f, .9f, .85f) : FLinearColor(1.f, .65f, .42f)));
	PlacementText->SetText(!Definition ? FText::GetEmpty() : bCanPlace
		? LOCTEXT("Ready", "Ready to place") : LOCTEXT("Blocked", "Placement unavailable"));
}

void UNGBuildPanel::BuildCatalog()
{
	auto* Frame = WidgetTree->ConstructWidget<USizeBox>();
	Frame->SetWidthOverride(472.f);
	Frame->SetHeightOverride(342.f);
	Views->AddChild(Frame);
	auto* Border = WidgetTree->ConstructWidget<UBorder>();
	Border->SetBrushColor(FLinearColor(.025f, .045f, .06f, .98f));
	Border->SetPadding(FMargin(18.f, 14.f));
	Frame->SetContent(Border);
	auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
	Border->SetContent(Body);

	auto* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Body->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
	auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
	Title->SetText(LOCTEXT("CatalogTitle", "Building blocks"));
	auto* TitleSlot = Header->AddChildToHorizontalBox(Title);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TitleSlot->SetVerticalAlignment(VAlign_Center);
	auto* Close = WidgetTree->ConstructWidget<UButton>();
	auto* CloseLabel = WidgetTree->ConstructWidget<UTextBlock>();
	CloseLabel->SetText(LOCTEXT("Close", "Close"));
	Close->SetContent(CloseLabel);
	Close->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseClicked);
	Header->AddChildToHorizontalBox(Close);

	auto* Filters = WidgetTree->ConstructWidget<UHorizontalBox>();
	Body->AddChildToVerticalBox(Filters)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	Search = WidgetTree->ConstructWidget<UEditableTextBox>();
	Search->SetHintText(LOCTEXT("Search", "Search blocks"));
	Search->OnTextChanged.AddUniqueDynamic(this, &ThisClass::SearchChanged);
	auto* SearchSlot = Filters->AddChildToHorizontalBox(Search);
	SearchSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	SearchSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	Categories = WidgetTree->ConstructWidget<UComboBoxString>();
	Categories->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::CategoryChanged);
	Filters->AddChildToHorizontalBox(Categories);
	Entries = WidgetTree->ConstructWidget<UScrollBox>();
	Body->AddChildToVerticalBox(Entries)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NoResults = WidgetTree->ConstructWidget<UTextBlock>();
	NoResults->SetText(LOCTEXT("NoResults", "No blocks match these filters"));
	Body->AddChildToVerticalBox(NoResults);
}

void UNGBuildPanel::OpenCatalog()
{
	auto* Pawn = Cast<ANextgenoneCharacter>(GetOwningPlayerPawn());
	auto* Input = UPlayerInputSubsystem::GetInputSubsystem(this);
	if (!Pawn || !Input || !Views || CatalogPolicy.IsValid() || !Pawn->Building->IsBuilding()) return;

	CatalogSource = Pawn->Building;
	CatalogInput = Input;
	Views->SetActiveWidgetIndex(1);
	PanelSlot->SetAlignment(FVector2D(.5f, .5f));
	PanelSlot->SetPosition(FVector2D::ZeroVector);
	Search->SetText(FText::GetEmpty());
	RefreshCatalog();

	FPlayerInputPolicy Policy;
	Policy.bBlockGameplay = true;
	Policy.InputMode = EInputMode::UI;
	Policy.bSetCursorMode = true;
	Policy.CursorMode = EGamepadCursorMode::Grid;
	CatalogPolicy = Input->AcquireInputPolicy(this, Policy);
	Input->SetWidgetToFocus(Input->IsGamepad() ? static_cast<UWidget*>(Categories) : Search.Get());
}

void UNGBuildPanel::CloseCatalog()
{
	if (auto* Input = CatalogInput.Get()) Input->ReleaseInputPolicy(CatalogPolicy);
	CatalogInput.Reset();
	CatalogSource.Reset();
	CatalogPolicy.Invalidate();
	Catalog.Reset();
	if (!Views) return;
	Views->SetActiveWidgetIndex(0);
	PanelSlot->SetAlignment(FVector2D(.5f, 0.f));
	PanelSlot->SetPosition(FVector2D(0.f, 42.f));
	Entries->ClearChildren();
}

void UNGBuildPanel::RefreshCatalog()
{
	const auto* Source = CatalogSource.Get();
	if (!Source || !Views || Views->GetActiveWidgetIndex() != 1) return;
	TArray<TObjectPtr<UNGBuildDefinition>> Available(Source->GetAvailableBlueprints());
	if (Available == Catalog && Categories->GetOptionCount() > 0) return;
	Catalog = MoveTemp(Available);
	TArray<FString> Names;
	for (const UNGBuildDefinition* Entry : Catalog)
		if (!Entry->Category.IsEmpty()) Names.AddUnique(Entry->Category.ToString());
	Names.Sort();

	const FString All = LOCTEXT("AllCategories", "All categories").ToString();
	const FString Previous = Categories->GetSelectedOption();
	Categories->ClearOptions();
	Categories->AddOption(All);
	for (const FString& Name : Names) Categories->AddOption(Name);
	Categories->SetSelectedOption(Names.Contains(Previous) ? Previous : All);
	SearchChanged(Search->GetText());
}

void UNGBuildPanel::SearchChanged(const FText& SearchText)
{
	const auto* Source = CatalogSource.Get();
	if (!Source || !Entries) return;
	const FString Query = SearchText.ToString().TrimStartAndEnd();
	const FString Category = Categories->GetSelectedOption();
	const bool bFilterCategory = Categories->GetSelectedIndex() > 0;
	Entries->ClearChildren();
	for (const UNGBuildDefinition* Entry : Catalog)
	{
		const FString Label = Entry->DisplayName.ToString();
		const FString Group = Entry->Category.ToString();
		if ((bFilterCategory && Group != Category) || (!Query.IsEmpty() && !Label.Contains(Query) && !Group.Contains(Query))) continue;

		auto* Button = WidgetTree->ConstructWidget<UNGBuildCatalogButton>();
		Button->SetBackgroundColor(Entry == Source->GetSelectedBlueprint()
			? FLinearColor(.01f, .30f, .32f) : FLinearColor(.04f, .09f, .12f));
		Button->SetColorAndOpacity(FLinearColor::White);
		auto* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		if (!Entry->Icon.IsNull())
		{
			auto* Thumbnail = WidgetTree->ConstructWidget<USizeBox>();
			Thumbnail->SetWidthOverride(24.f);
			Thumbnail->SetHeightOverride(24.f);
			auto* Icon = WidgetTree->ConstructWidget<UImage>();
			Icon->SetBrushFromSoftTexture(Entry->Icon);
			Thumbnail->SetContent(Icon);
			Line->AddChildToHorizontalBox(Thumbnail)->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		}
		auto* Name = WidgetTree->ConstructWidget<UTextBlock>();
		Name->SetText(Entry->DisplayName);
		Line->AddChildToHorizontalBox(Name)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		auto* GroupLabel = WidgetTree->ConstructWidget<UTextBlock>();
		GroupLabel->SetText(Entry->Category);
		GroupLabel->SetColorAndOpacity(FSlateColor(FLinearColor(.52f, .68f, .70f)));
		Line->AddChildToHorizontalBox(GroupLabel);
		Line->SetVisibility(ESlateVisibility::HitTestInvisible);
		CastChecked<UButtonSlot>(Button->SetContent(Line))->SetPadding(FMargin(10.f, 6.f));
		Button->Bind(FSimpleDelegate::CreateUObject(this, &ThisClass::SelectBlueprint, Entry));
		Entries->AddChild(Button);
	}
	Entries->ScrollToStart();
	NoResults->SetVisibility(Entries->GetChildrenCount() == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UNGBuildPanel::CategoryChanged(FString Category, ESelectInfo::Type Selection)
{
	SearchChanged(Search->GetText());
}

void UNGBuildPanel::SelectBlueprint(const UNGBuildDefinition* Definition)
{
	if (auto* Source = CatalogSource.Get()) Source->ChooseBlueprint(Definition);
	CloseCatalog();
}

void UNGBuildPanel::CloseClicked()
{
	CloseCatalog();
}

FReply UNGBuildPanel::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (CatalogPolicy.IsValid() && FSlateApplication::Get().GetNavigationActionFromKey(Event) == EUINavigationAction::Back)
	{
		CloseCatalog();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UNGBuildPanel::NativeDestruct()
{
	CloseCatalog();
	Super::NativeDestruct();
}

UNGBuildHUD::UNGBuildHUD()
{
	WidgetClass = UNGBuildPanel::StaticClass();
}

void UNGBuildHUD::Enter()
{
	auto* Controller = GetPlayerController();
	if (!Controller || !Controller->GetLocalPlayer()) return;
	BoundController = Controller;
	Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::PawnChanged);
	PawnChanged(nullptr, Controller->GetPawn());
}

void UNGBuildHUD::Exit(FName Event)
{
	if (auto* Controller = BoundController.Get())
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::PawnChanged);
	BoundController.Reset();
	if (auto* Previous = Building.Get()) Previous->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::RefreshPanel);
	Building.Reset();
	if (auto* Input = CharacterInput.Get()) Input->OnBuildCatalogRequested.RemoveAll(this);
	CharacterInput.Reset();
	if (auto* Panel = Cast<UNGBuildPanel>(GetWidget())) Panel->CloseCatalog();
	if (GetWidget()) Super::Exit(Event);
}

void UNGBuildHUD::PawnChanged(APawn* Previous, APawn* Current)
{
	if (auto* OldBuilding = Building.Get()) OldBuilding->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::RefreshPanel);
	if (auto* Input = CharacterInput.Get()) Input->OnBuildCatalogRequested.RemoveAll(this);
	if (auto* Panel = Cast<UNGBuildPanel>(GetWidget())) Panel->CloseCatalog();
	const auto* Pawn = Cast<ANextgenoneCharacter>(Current);
	Building = Pawn ? Pawn->Building.Get() : nullptr;
	CharacterInput = Pawn ? Pawn->GameplayInput.Get() : nullptr;
	if (auto* NewBuilding = Building.Get()) NewBuilding->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshPanel);
	if (auto* Input = CharacterInput.Get()) Input->OnBuildCatalogRequested.AddUObject(this, &ThisClass::OpenCatalog);
	RefreshPanel();
}

void UNGBuildHUD::RefreshPanel()
{
	const bool bShow = Building.IsValid() && Building->IsBuilding();
	if (bShow && !GetWidget()) Super::Enter();
	if (auto* Panel = Cast<UNGBuildPanel>(GetWidget()))
	{
		if (bShow) Panel->RefreshCatalog();
		else
		{
			Panel->CloseCatalog();
			Super::Exit(NAME_None);
		}
	}
}

void UNGBuildHUD::OpenCatalog()
{
	if (auto* Panel = Cast<UNGBuildPanel>(GetWidget())) Panel->OpenCatalog();
}

#undef LOCTEXT_NAMESPACE
