#include "Gameplay/Building/NGBuildHUD.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Building/NGBuildBlockPickerWidget.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildIconRenderer.h"
#include "Gameplay/Building/NGBuildTags.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "HFSMState.h"
#include "Input/NGGameplayInputConfig.h"
#include "Input/PlayerInputSubsystem.h"
#include "Input/UIInputHintWidget.h"
#include "LayoutTemplate/LayoutTemplatesSorter.h"
#include "LayoutTemplate/UILayoutTemplate.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "NGBuildHUD"

TSharedRef<SWidget> UNGBuildPanel::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		auto* Border = WidgetTree->ConstructWidget<UBorder>();
		Border->SetBrushColor(FLinearColor(.025f, .045f, .06f, .94f));
		Border->SetPadding(FMargin(18.f, 14.f));
		Border->SetVisibility(ESlateVisibility::HitTestInvisible);

		PanelSlot = Canvas->AddChildToCanvas(Border);
		PanelSlot->SetAnchors(FAnchors(.5f, 1.f));
		PanelSlot->SetAlignment(FVector2D(.5f, 1.f));
		PanelSlot->SetPosition(FVector2D(0.f, -24.f));
		PanelSlot->SetAutoSize(true);

		auto* OuterRows = WidgetTree->ConstructWidget<UVerticalBox>();
		Border->SetContent(OuterRows);

		auto* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		OuterRows->AddChildToVerticalBox(TopRow);

		auto* IconBox = WidgetTree->ConstructWidget<USizeBox>();
		IconBox->SetWidthOverride(64.f);
		IconBox->SetHeightOverride(64.f);
		auto* IconSlot = TopRow->AddChildToHorizontalBox(IconBox);
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));

		SelectedBlockIcon = WidgetTree->ConstructWidget<UImage>();
		IconBox->SetContent(SelectedBlockIcon);

		auto* InfoRows = WidgetTree->ConstructWidget<UVerticalBox>();
		auto* InfoSlot = TopRow->AddChildToHorizontalBox(InfoRows);
		InfoSlot->SetVerticalAlignment(VAlign_Center);

		BlueprintText = WidgetTree->ConstructWidget<UTextBlock>();
		BlueprintText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 13));
		InfoRows->AddChildToVerticalBox(BlueprintText)->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));

		PlacementText = WidgetTree->ConstructWidget<UTextBlock>();
		PlacementText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11));
		InfoRows->AddChildToVerticalBox(PlacementText);

		BrushText = WidgetTree->ConstructWidget<UTextBlock>();
		BrushText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10));
		BrushText->SetColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.84f, 0.90f)));
		InfoRows->AddChildToVerticalBox(BrushText);

		ControlsHints = WidgetTree->ConstructWidget<UUIInputHintsWidget>();
		OuterRows->AddChildToVerticalBox(ControlsHints)->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}
	return Super::RebuildWidget();
}

void UNGBuildPanel::SetHintDefinitions(const TArray<FUIInputHintEntry>& InBuildHints, TSubclassOf<UUIKeyHintWidget> InHintWidgetClass)
{
	CustomBuildHints = InBuildHints;
	HintWidgetClass = InHintWidgetClass;
	bHintsInitialized = false;
}

void UNGBuildPanel::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const auto* Pawn = Cast<ANextgenoneCharacter>(GetOwningPlayerPawn());
	if (!Pawn || !Pawn->Building) return;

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
				{
					FUIInputHintEntry PickerEntry;
					PickerEntry.Action = FindAction(TEXT("Input.Build.Catalog"));
					PickerEntry.KeyboardFallbackKey = EKeys::RightMouseButton;
					PickerEntry.GamepadFallbackKey = EKeys::Gamepad_DPad_Up;
					PickerEntry.Label = LOCTEXT("HintBlocks", "Blocks");
					PickerEntry.bHideIfUnbound = true;
					Defaults.Add(PickerEntry);
				}
				Defaults.Add(MakeEntry(TEXT("Input.Build.Wheel"), LOCTEXT("HintRotateWheel", "Rotate")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Clockwise"), LOCTEXT("HintRotatePad", "Rotate"), nullptr, TEXT("Input.Build.Reverse")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Rotate"), LOCTEXT("HintRotate90", "90°")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Step"), LOCTEXT("HintStep", "Step")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Raise"), LOCTEXT("HintHeight", "Height"), nullptr, TEXT("Input.Build.Lower")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.PreviousCandidate"), LOCTEXT("HintTarget", "Target"), nullptr, TEXT("Input.Build.NextCandidate")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Camera"), LOCTEXT("HintCamera", "Camera")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.NextBlueprint"), LOCTEXT("HintNext", "Next")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Demolish"), LOCTEXT("HintDemolish", "Demolish")));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Undo"), LOCTEXT("HintUndo", "Undo"), Modifier));
				Defaults.Add(MakeEntry(TEXT("Input.Build.Close"), LOCTEXT("HintExit", "Exit")));
				ControlsHints->SetHints(Defaults);
			}
		}
	}

	const auto* Builder = Pawn->Building.Get();
	const auto* Definition = Builder->GetSelectedBlueprint();
	if (LastDefinition.Get() != Definition)
	{
		LastDefinition = Definition;
		if (SelectedBlockIcon && Definition)
		{
			if (UNGBuildIconRenderer* Renderer = UNGBuildIconRenderer::Get(this))
			{
				Renderer->ApplyIconToImage(Definition, SelectedBlockIcon);
			}
		}
		OnSelectedBlueprintChanged(Definition);
	}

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

UNGBuildHUD::UNGBuildHUD()
{
	WidgetClass = UNGBuildPanel::StaticClass();
	BlockPickerWidgetClass = UNGBuildBlockPickerWidget::StaticClass();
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
	CloseBlockPicker();
	if (auto* Controller = BoundController.Get())
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::PawnChanged);
	BoundController.Reset();
	if (auto* Previous = Building.Get()) Previous->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::RefreshPanel);
	Building.Reset();
	if (auto* Input = CharacterInput.Get()) Input->OnBuildCatalogRequested.RemoveAll(this);
	CharacterInput.Reset();
	if (GetWidget()) Super::Exit(Event);
}

void UNGBuildHUD::PawnChanged(APawn* Previous, APawn* Current)
{
	CloseBlockPicker();
	if (auto* OldBuilding = Building.Get()) OldBuilding->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::RefreshPanel);
	if (auto* Input = CharacterInput.Get()) Input->OnBuildCatalogRequested.RemoveAll(this);
	const auto* Pawn = Cast<ANextgenoneCharacter>(Current);
	Building = Pawn ? Pawn->Building.Get() : nullptr;
	CharacterInput = Pawn ? Pawn->GameplayInput.Get() : nullptr;
	if (auto* NewBuilding = Building.Get()) NewBuilding->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshPanel);
	if (auto* Input = CharacterInput.Get()) Input->OnBuildCatalogRequested.AddUObject(this, &ThisClass::ToggleBlockPicker);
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
			Panel->SetHintDefinitions(BuildHints, HintWidgetClass);
		}
	}
	if (!bShow)
	{
		CloseBlockPicker();
		if (GetWidget()) Super::Exit(NAME_None);
	}
	else if (BlockPicker && BlockPicker->IsPickerOpen())
	{
		BlockPicker->RefreshPicker();
	}
}

void UNGBuildHUD::ToggleBlockPicker()
{
	if (!Building.IsValid() || !Building->IsBuilding()) return;
	if (BlockPicker && BlockPicker->IsPickerOpen())
	{
		CloseBlockPicker();
		return;
	}

	APlayerController* PC = GetPlayerController();
	if (!PC || !PC->GetLocalPlayer()) return;

	UClass* PickerClass = BlockPickerWidgetClass ? BlockPickerWidgetClass.Get() : UNGBuildBlockPickerWidget::StaticClass();
	if (!BlockPicker)
	{
		BlockPicker = CreateWidget<UNGBuildBlockPickerWidget>(PC, PickerClass);
		if (!BlockPicker) return;
		BlockPicker->SetMountedState(GetState());
		BlockPicker->SetHintConfig(PickerHints, HintWidgetClass);
		BlockPicker->OnPickerClosed.BindUObject(this, &ThisClass::CloseBlockPicker);

		bool bMountedToLayout = false;
		if (BlockPickerPlaceholderID.IsValid() && GetState())
		{
			UHFSMStateComponent* SorterComp = nullptr;
			GetState()->GetClosestComponentInHierarchyUp(ULayoutTemplatesSorter::StaticClass(), SorterComp);
			if (auto* Sorter = Cast<ULayoutTemplatesSorter>(SorterComp))
			{
				PickerLayout = Sorter->GetLayer(BlockPickerLayer);
			}
			if (!PickerLayout)
			{
				UHFSMStateComponent* LayoutComp = nullptr;
				GetState()->GetClosestComponentInHierarchyUp(UUILayoutTemplate::StaticClass(), LayoutComp);
				PickerLayout = Cast<UUILayoutTemplate>(LayoutComp);
			}
			if (PickerLayout && PickerLayout->GetPlaceholders().Contains(BlockPickerPlaceholderID))
			{
				bMountedToLayout = PickerLayout->MountWidgetTo(BlockPicker, BlockPickerPlaceholderID);
			}
		}
		if (!bMountedToLayout)
		{
			PickerLayout = nullptr;
			BlockPicker->AddToPlayerScreen(50);
		}
	}

	BlockPicker->OpenPicker(Building.Get());
}

void UNGBuildHUD::CloseBlockPicker()
{
	if (!BlockPicker) return;
	UNGBuildBlockPickerWidget* PickerToClose = BlockPicker;
	BlockPicker = nullptr;

	PickerToClose->OnPickerClosed.Unbind();
	PickerToClose->ClosePicker();
	PickerToClose->SetMountedState(nullptr);

	if (PickerLayout && BlockPickerPlaceholderID.IsValid())
	{
		PickerLayout->DemountWidget(PickerToClose, BlockPickerPlaceholderID);
	}
	else
	{
		PickerToClose->RemoveFromParent();
	}
	PickerLayout = nullptr;
}

#undef LOCTEXT_NAMESPACE
