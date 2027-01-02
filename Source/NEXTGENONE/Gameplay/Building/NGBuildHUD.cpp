#include "Gameplay/Building/NGBuildHUD.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Building/NGBuildBlockPickerWidget.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildSurface.h"
#include "Gameplay/Building/NGBuildIconRenderer.h"
#include "Gameplay/Building/NGBuildTags.h"
#include "Gameplay/Building/NGBuiltStructure.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "HFSMState.h"
#include "Input/NGGameplayInputConfig.h"
#include "Input/PlayerInputSubsystem.h"
#include "Input/UIInputHintWidget.h"
#include "LayoutTemplate/LayoutTemplatesSorter.h"
#include "LayoutTemplate/UILayoutTemplate.h"
#include "Style/NGUIStyle.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "NGBuildHUD"

TSharedRef<SWidget> UNGBuildPanel::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		auto* OuterRows = WidgetTree->ConstructWidget<UVerticalBox>();
		auto* GlassPanel = NGUIStyle::WrapInBlurredGlassPanel(WidgetTree, OuterRows, FMargin(18.f, 14.f));
		GlassPanel->SetVisibility(ESlateVisibility::HitTestInvisible);

		PanelSlot = Canvas->AddChildToCanvas(GlassPanel);
		PanelSlot->SetAnchors(FAnchors(.5f, 1.f));
		PanelSlot->SetAlignment(FVector2D(.5f, 1.f));
		PanelSlot->SetPosition(FVector2D(0.f, -24.f));
		PanelSlot->SetAutoSize(true);

		auto* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		OuterRows->AddChildToVerticalBox(TopRow);

		auto* IconFrame = WidgetTree->ConstructWidget<UBorder>();
		NGUIStyle::ApplyGlassBorder(IconFrame, NGUIStyle::SubPanelFill, NGUIStyle::BorderSubtle, NGUIStyle::CardCornerRadius, NGUIStyle::BorderThickness, FMargin(4.f));
		auto* IconBox = WidgetTree->ConstructWidget<USizeBox>();
		IconBox->SetWidthOverride(64.f);
		IconBox->SetHeightOverride(64.f);
		IconFrame->SetContent(IconBox);
		auto* IconSlot = TopRow->AddChildToHorizontalBox(IconFrame);
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));

		SelectedBlockIcon = WidgetTree->ConstructWidget<UImage>();
		IconBox->SetContent(SelectedBlockIcon);

		auto* InfoRows = WidgetTree->ConstructWidget<UVerticalBox>();
		auto* InfoSlot = TopRow->AddChildToHorizontalBox(InfoRows);
		InfoSlot->SetVerticalAlignment(VAlign_Center);

		BlueprintText = WidgetTree->ConstructWidget<UTextBlock>();
		BlueprintText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 13));
		BlueprintText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextPrimary));
		InfoRows->AddChildToVerticalBox(BlueprintText)->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));

		PlacementText = WidgetTree->ConstructWidget<UTextBlock>();
		PlacementText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11));
		InfoRows->AddChildToVerticalBox(PlacementText);

		BrushText = WidgetTree->ConstructWidget<UTextBlock>();
		BrushText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 10));
		BrushText->SetColorAndOpacity(FSlateColor(NGUIStyle::TextSecondary));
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

	const auto* Builder = Pawn->Building.Get();
	const bool bDemolish = Builder->IsDemolishMode();
	if (bLastDemolishMode != bDemolish)
	{
		bLastDemolishMode = bDemolish;
		bHintsInitialized = false;
	}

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
				if (bDemolish)
				{
					Defaults.Add(MakeEntry(TEXT("Input.Build.Place"), LOCTEXT("HintDemolishConfirm", "Dismantle")));
					Defaults.Add(MakeEntry(TEXT("Input.Build.Demolish"), LOCTEXT("HintBackToBuild", "Build Mode")));
					{
						FUIInputHintEntry PickerEntry;
						PickerEntry.Action = FindAction(TEXT("Input.Build.Catalog"));
						PickerEntry.KeyboardFallbackKey = EKeys::RightMouseButton;
						PickerEntry.GamepadFallbackKey = EKeys::Gamepad_DPad_Up;
						PickerEntry.Label = LOCTEXT("HintBlocks", "Blocks");
						PickerEntry.bHideIfUnbound = true;
						Defaults.Add(PickerEntry);
					}
					Defaults.Add(MakeEntry(TEXT("Input.Build.Undo"), LOCTEXT("HintUndo", "Undo"), Modifier));
					Defaults.Add(MakeEntry(TEXT("Input.Build.Close"), LOCTEXT("HintExit", "Exit")));
				}
				else
				{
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
					Defaults.Add(MakeEntry(TEXT("Input.Build.Demolish"), LOCTEXT("HintDemolish", "Demolish")));
					Defaults.Add(MakeEntry(TEXT("Input.Build.Wheel"), LOCTEXT("HintRotateWheel", "Rotate")));
					Defaults.Add(MakeEntry(TEXT("Input.Build.Rotate"), LOCTEXT("HintRotate90", "90°")));
					Defaults.Add(MakeEntry(TEXT("Input.Build.Raise"), LOCTEXT("HintHeight", "Height"), nullptr, TEXT("Input.Build.Lower")));
					Defaults.Add(MakeEntry(TEXT("Input.Build.Undo"), LOCTEXT("HintUndo", "Undo"), Modifier));
					Defaults.Add(MakeEntry(TEXT("Input.Build.Close"), LOCTEXT("HintExit", "Exit")));
				}
				ControlsHints->SetHints(Defaults);
			}
		}
	}

	if (bDemolish)
	{
		const ANGBuiltStructure* Target = Builder->GetDemolishTarget();
		const UNGBuildDefinition* TargetDef = Target ? Target->GetDefinition() : nullptr;
		if (LastDefinition.Get() != TargetDef)
		{
			LastDefinition = TargetDef;
			if (SelectedBlockIcon && TargetDef)
			{
				if (UNGBuildIconRenderer* Renderer = UNGBuildIconRenderer::Get(this))
				{
					Renderer->ApplyIconToImage(TargetDef, SelectedBlockIcon);
				}
			}
			OnSelectedBlueprintChanged(TargetDef);
		}
		if (BlueprintText)
		{
			BlueprintText->SetText(TargetDef
				? FText::Format(LOCTEXT("DemolishTargetName", "DEMOLISH  •  {0}"), TargetDef->DisplayName)
				: LOCTEXT("DemolishModeTitle", "DEMOLISH MODE"));
		}
		if (PlacementText)
		{
			PlacementText->SetColorAndOpacity(FSlateColor(Target ? NGUIStyle::StatusWarning : NGUIStyle::TextSecondary));
			if (Target && TargetDef)
			{
				const FText Cost = TargetDef->FormatCostText();
				PlacementText->SetText(Cost.IsEmpty()
					? FText::Format(LOCTEXT("DemolishReadyNoCost", "HP {0}/{1}  •  Click to dismantle"),
						FMath::RoundToInt(Target->GetHealth()), FMath::RoundToInt(Target->GetMaxHealth()))
					: FText::Format(LOCTEXT("DemolishReadyCost", "HP {0}/{1}  •  Refund {2}% ({3})"),
						FMath::RoundToInt(Target->GetHealth()), FMath::RoundToInt(Target->GetMaxHealth()),
						FMath::RoundToInt(TargetDef->RefundRatio * 100.f), Cost));
			}
			else
			{
				PlacementText->SetText(LOCTEXT("DemolishAim", "Aim at a built structure to dismantle"));
			}
		}
		if (BrushText) BrushText->SetText(FText::GetEmpty());
		return;
	}

	const auto* Definition = Builder->GetSelectedBlueprint();
	if (LastDefinition.Get() != Definition)
	{
		LastDefinition = Definition;
		LastSnap = FIntPoint(-1, -1);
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
	const bool bCanAfford = Definition && Builder->CanAffordBlueprint(Definition);
	const bool bCanPlace = Builder->HasValidPlacement();
	if (PlacementText)
	{
		PlacementText->SetColorAndOpacity(FSlateColor(bCanPlace ? NGUIStyle::StatusPositive : NGUIStyle::StatusWarning));
		if (!Definition) PlacementText->SetText(FText::GetEmpty());
		else if (!bCanAfford) PlacementText->SetText(FText::Format(LOCTEXT("NoResources", "Not enough resources ({0})"), Definition->FormatCostText()));
		else if (bCanPlace)
		{
			const FText Cost = Definition->FormatCostText();
			PlacementText->SetText(Cost.IsEmpty() ? LOCTEXT("Ready", "Ready to place")
				: FText::Format(LOCTEXT("ReadyCost", "Ready to place  •  {0}"), Cost));
		}
		else PlacementText->SetText(LOCTEXT("Blocked", "Placement unavailable"));
	}

	const FIntVector4 Brush(Builder->GetRotationDegrees(), Builder->GetRotationStep(), -Builder->GetDepthSteps() * 10,
		FMath::RoundToInt(Builder->GetStability() * 100.f));
	const ENGBuildPlacementMode Mode = Definition ? Definition->PlacementMode : ENGBuildPlacementMode::Auto;
	const int32 SnapCountDisplay = Mode == ENGBuildPlacementMode::SurfaceProp ? -2
		: (Builder->IsSnappingEnabled() ? Builder->GetCandidateCount() : -1);
	const FIntPoint Snap(Builder->GetCandidateIndex(), SnapCountDisplay);
	if (BrushText && (LastBrush != Brush || LastSnap != Snap))
	{
		LastBrush = Brush;
		LastSnap = Snap;
		const FText SnapState = Snap.Y == -2 ? LOCTEXT("SnapDecor", "Free (Decor)")
			: Snap.Y < 0 ? LOCTEXT("SnapOff", "Snap off")
			: Snap.Y == 0 ? (Mode == ENGBuildPlacementMode::SlotAttachment ? LOCTEXT("SnapSlot", "Slot snap")
				: Mode == ENGBuildPlacementMode::GridModule ? LOCTEXT("SnapPort", "Port snap")
				: LOCTEXT("SnapOn", "Snap on"))
			: FText::Format(LOCTEXT("SnapTarget", "Snap {0}/{1}"), Snap.X + 1, Snap.Y);
		const FText BrushFormat = Definition && NGBuildSurface::IsLargeAssembly(*Definition)
			? LOCTEXT("AssemblyBrush", "{0}    {1}°    Step {2}°    Offset {3} cm    Stability {4}%")
			: LOCTEXT("Brush", "{0}    {1}°    Step {2}°    Offset {3}%    Stability {4}%");
		BrushText->SetText(FText::Format(BrushFormat,
			SnapState, Brush.X, Brush.Y, Brush.Z, Brush.W));
	}
}

UNGBuildHUD::UNGBuildHUD()
{
	WidgetClass = UNGBuildPanel::StaticClass();
}

void UNGBuildHUD::Enter()
{
	Super::Enter();
	if (auto* Panel = Cast<UNGBuildPanel>(GetWidget()))
	{
		Panel->SetHintDefinitions(BuildHints, HintWidgetClass);
	}
}

#undef LOCTEXT_NAMESPACE
