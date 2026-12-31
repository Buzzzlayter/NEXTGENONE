#include "Gameplay/Building/NGBuildHUD.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildTags.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "Input/NGGameplayInputConfig.h"
#include "Input/UIInputHintWidget.h"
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
		BlueprintText = WidgetTree->ConstructWidget<UTextBlock>();
		Rows->AddChildToVerticalBox(BlueprintText)->SetPadding(FMargin(0.f, 0.f, 0.f, 3.f));
		PlacementText = WidgetTree->ConstructWidget<UTextBlock>();
		Rows->AddChildToVerticalBox(PlacementText);
		BrushText = WidgetTree->ConstructWidget<UTextBlock>();
		Rows->AddChildToVerticalBox(BrushText);
		ControlsHints = WidgetTree->ConstructWidget<UUIInputHintsWidget>();
		Rows->AddChildToVerticalBox(ControlsHints)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
		Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		BuildCatalog();
	}
	return Super::RebuildWidget();
}

void UNGBuildPanel::NativeConstruct()
{
	Super::NativeConstruct();
	if (CloseButton) CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseClicked);
	if (Search) Search->OnTextChanged.AddUniqueDynamic(this, &ThisClass::SearchChanged);
	if (Categories) Categories->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::CategoryChanged);
}

void UNGBuildPanel::SetHintDefinitions(const TArray<FUIInputHintEntry>& InBuildHints, const TArray<FUIInputHintEntry>& InCatalogHints,
	TSubclassOf<UUIKeyHintWidget> InHintWidgetClass)
{
	CustomBuildHints = InBuildHints;
	CustomCatalogHints = InCatalogHints;
	HintWidgetClass = InHintWidgetClass;
	bHintsInitialized = false;
}

void UNGBuildPanel::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const auto* Pawn = Cast<ANextgenoneCharacter>(GetOwningPlayerPawn());
	if (!Pawn || !BlueprintText || !PlacementText) return;
	const auto* Input = UPlayerInputSubsystem::GetInputSubsystem(this);
	const bool bGamepad = Input && Input->IsGamepad();
	if (!bHintsInitialized)
	{
		bHintsInitialized = true;
		if (ControlsHints)
		{
			if (HintWidgetClass) ControlsHints->SetHintWidgetClass(HintWidgetClass);
			if (!CustomBuildHints.IsEmpty())
			{
				ControlsHints->SetHints(CustomBuildHints);
			}
			else if (const auto* Config = Pawn->GameplayInput ? Pawn->GameplayInput->InputConfig.Get() : nullptr)
			{
				const auto FindAction = [Config](const FName& TagName) -> const UInputAction*
				{
					const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TagName, false);
					if (!Tag.IsValid()) return nullptr;
					if (const UInputAction* Ability = Config->FindAbilityInputAction(Tag)) return Ability;
					return Config->FindNativeInputAction(Tag);
				};
				const UInputAction* Modifier = FindAction(TEXT("Input.Build.Modifier"));
				auto MakeEntry = [&FindAction](const FName& TagName, const FText& Label, const UInputAction* Mod = nullptr, const FName& PairTag = NAME_None)
				{
					FUIInputHintEntry Entry;
					Entry.Action = FindAction(TagName);
					Entry.ModifierAction = Mod;
					if (!PairTag.IsNone()) Entry.SecondaryAction = FindAction(PairTag);
					Entry.Label = Label;
					Entry.bHideIfUnbound = true;
					return Entry;
				};
				TArray<FUIInputHintEntry> Defaults;
				Defaults.Add(MakeEntry(TEXT("Input.Build.Place"), LOCTEXT("HintPlace", "Place")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Wheel"), LOCTEXT("HintRotateWheel", "Rotate")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Clockwise"), LOCTEXT("HintRotatePad", "Rotate"), nullptr, TEXT("Input.Build.Reverse")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Rotate"), LOCTEXT("HintRotate90", "90°")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Step"), LOCTEXT("HintStep", "Step")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Raise"), LOCTEXT("HintHeight", "Height"), nullptr, TEXT("Input.Build.Lower")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Snap"), LOCTEXT("HintSnap", "Snap")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.PreviousCandidate"), LOCTEXT("HintTarget", "Target"), nullptr, TEXT("Input.Build.NextCandidate")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Camera"), LOCTEXT("HintCamera", "Camera")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Catalog"), LOCTEXT("HintCatalog", "Catalog")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.NextBlueprint"), LOCTEXT("HintNext", "Next")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Demolish"), LOCTEXT("HintDemolish", "Demolish")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Undo"), LOCTEXT("HintUndo", "Undo"), Modifier));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Close"), LOCTEXT("HintExit", "Exit")));
				ControlsHints->SetHints(Defaults);
			}
		}
		if (CatalogHints)
		{
			if (HintWidgetClass) CatalogHints->SetHintWidgetClass(HintWidgetClass);
			if (!CustomCatalogHints.IsEmpty())
			{
				CatalogHints->SetHints(CustomCatalogHints);
			}
			else
			{
				auto MakePadHint = [](const FKey& PadKey, const FText& Label)
				{
					FUIInputHintEntry Entry;
					Entry.GamepadFallbackKey = PadKey;
					Entry.Label = Label;
					Entry.bHideIfUnbound = true;
					return Entry;
				};
				TArray<FUIInputHintEntry> Defaults;
				Defaults.Add(MakePadHint(EKeys::Gamepad_DPad_Up, LOCTEXT("CatBlock", "Block")));
				Defaults.Add(MakePadHint(EKeys::Gamepad_DPad_Right, LOCTEXT("CatGroup", "Group")));
				Defaults.Add(MakePadHint(EKeys::Gamepad_FaceButton_Bottom, LOCTEXT("CatSelect", "Select")));
				Defaults.Add(MakePadHint(EKeys::Gamepad_FaceButton_Right, LOCTEXT("CatBack", "Back")));
				CatalogHints->SetHints(Defaults);
			}
		}
	}
	if (CatalogHints) CatalogHints->SetVisibility(bGamepad ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (CatalogPolicy.IsValid()) return;
	const auto* Builder = Pawn->Building.Get();
	const auto* Definition = Builder->GetSelectedBlueprint();
	if (BlueprintText) BlueprintText->SetText(Definition ? Definition->DisplayName : LOCTEXT("NoBlueprint", "No blueprints in inventory"));
	const bool bCanPlace = Builder->HasValidPlacement();
	if (PlacementText)
	{
		PlacementText->SetColorAndOpacity(FSlateColor(bCanPlace ? FLinearColor(.35f, .9f, .85f) : FLinearColor(1.f, .65f, .42f)));
		PlacementText->SetText(!Definition ? FText::GetEmpty() : bCanPlace
			? LOCTEXT("Ready", "Ready to place") : LOCTEXT("Blocked", "Placement unavailable"));
	}
	const FIntVector4 Brush(Builder->GetRotationDegrees(), Builder->GetRotationStep(), Builder->GetDepthSteps() * 10,
		FMath::RoundToInt(Builder->GetStability() * 100.f));
	const FIntPoint Snap(Builder->GetCandidateIndex(), Builder->IsSnappingEnabled() ? Builder->GetCandidateCount() : -1);
	if (BrushText && (LastBrush != Brush || LastSnap != Snap))
	{
		LastBrush = Brush;
		LastSnap = Snap;
		const FText SnapState = Snap.Y < 0 ? LOCTEXT("SnapOff", "Snap off") : Snap.Y == 0 ? LOCTEXT("SnapOn", "Snap on")
			: FText::Format(LOCTEXT("SnapTarget", "Snap {0}/{1}"), Snap.X + 1, Snap.Y);
		BrushText->SetText(FText::Format(LOCTEXT("Brush", "{0}    {1}°    Step {2}°    Depth {3}%    Stability {4}%"),
			SnapState, Brush.X, Brush.Y, Brush.Z, Brush.W));
	}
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
	CloseButton = WidgetTree->ConstructWidget<UButton>();
	auto* CloseLabel = WidgetTree->ConstructWidget<UTextBlock>();
	CloseLabel->SetText(LOCTEXT("Close", "Close"));
	CloseButton->SetContent(CloseLabel);
	CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseClicked);
	Header->AddChildToHorizontalBox(CloseButton);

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
	Entries->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
	Body->AddChildToVerticalBox(Entries)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NoResults = WidgetTree->ConstructWidget<UTextBlock>();
	NoResults->SetText(LOCTEXT("NoResults", "No blocks match these filters"));
	Body->AddChildToVerticalBox(NoResults);
	CatalogHints = WidgetTree->ConstructWidget<UUIInputHintsWidget>();
	Body->AddChildToVerticalBox(CatalogHints)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
}

void UNGBuildPanel::OpenCatalog()
{
	auto* Pawn = Cast<ANextgenoneCharacter>(GetOwningPlayerPawn());
	auto* Input = UPlayerInputSubsystem::GetInputSubsystem(this);
	if (!Pawn || !Input || !Views || CatalogPolicy.IsValid() || !Pawn->Building->IsBuilding()) return;

	CatalogSource = Pawn->Building;
	CatalogInput = Input;
	Views->SetActiveWidgetIndex(1);
	if (PanelSlot)
	{
		PanelSlot->SetAlignment(FVector2D(.5f, .5f));
		PanelSlot->SetPosition(FVector2D::ZeroVector);
	}
	if (Search) Search->SetText(FText::GetEmpty());
	RefreshCatalog();

	FPlayerInputPolicy Policy;
	Policy.bBlockGameplay = true;
	Policy.InputMode = EInputMode::UI;
	Policy.bSetCursorMode = true;
	Policy.CursorMode = EGamepadCursorMode::Grid;
	CatalogPolicy = Input->AcquireInputPolicy(this, Policy);
	if (Input->IsGamepad()) FocusCatalogEntry(SelectedRow);
	else Input->SetWidgetToFocus(Search.Get());
}

void UNGBuildPanel::FocusCatalogEntry(int32 Index)
{
	auto* Input = CatalogInput.Get();
	if (!Input || !Entries) return;
	const int32 Count = Entries->GetChildrenCount();
	if (!Count)
	{
		Input->SetWidgetToFocus(Categories);
		return;
	}
	auto* Row = Entries->GetChildAt((Index + Count) % Count);
	if (!Row) return;
	Input->SetWidgetToFocus(Row);
	Row->SetUserFocus(GetOwningPlayer());
	Entries->ScrollWidgetIntoView(Row, false, EDescendantScrollDestination::IntoView);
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
	if (PanelSlot)
	{
		PanelSlot->SetAlignment(FVector2D(.5f, 0.f));
		PanelSlot->SetPosition(FVector2D(0.f, 42.f));
	}
	if (Entries) Entries->ClearChildren();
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
	SelectedRow = 0;
	for (const UNGBuildDefinition* Entry : Catalog)
	{
		const FString Label = Entry->DisplayName.ToString();
		const FString Group = Entry->Category.ToString();
		if ((bFilterCategory && Group != Category) || (!Query.IsEmpty() && !Label.Contains(Query) && !Group.Contains(Query))) continue;

		auto* Button = WidgetTree->ConstructWidget<UNGBuildCatalogButton>();
		if (Entry == Source->GetSelectedBlueprint()) SelectedRow = Entries->GetChildrenCount();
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
	if (CatalogPolicy.IsValid() && Event.GetKey().IsGamepadKey() && !Categories->IsOpen())
	{
		const auto Direction = FSlateApplication::Get().GetNavigationDirectionFromKey(Event);
		if (Direction == EUINavigation::Left || Direction == EUINavigation::Right)
		{
			const int32 Count = Categories->GetOptionCount();
			if (Count)
			{
				const int32 Delta = Direction == EUINavigation::Left ? -1 : 1;
				Categories->SetSelectedIndex((Categories->GetSelectedIndex() + Count + Delta) % Count);
				FocusCatalogEntry(SelectedRow);
			}
			return FReply::Handled();
		}
		if (Direction == EUINavigation::Up || Direction == EUINavigation::Down)
		{
			int32 Index = SelectedRow;
			for (int32 Row = 0; Row < Entries->GetChildrenCount(); ++Row)
				if (Entries->GetChildAt(Row)->HasUserFocus(GetOwningPlayer()))
				{
					Index = Row;
					break;
				}
			FocusCatalogEntry(Index + (Direction == EUINavigation::Up ? -1 : 1));
			return FReply::Handled();
		}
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
	if (bShow && !GetWidget())
	{
		Super::Enter();
		if (auto* Panel = Cast<UNGBuildPanel>(GetWidget()))
		{
			Panel->SetHintDefinitions(BuildHints, CatalogHints, HintWidgetClass);
		}
	}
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
