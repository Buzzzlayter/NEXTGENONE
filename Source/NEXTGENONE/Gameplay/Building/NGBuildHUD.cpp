#include "Gameplay/Building/NGBuildHUD.h"
#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"

#define LOCTEXT_NAMESPACE "NGBuildHUD"

TSharedRef<SWidget> UNGBuildPanel::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		auto* Border = WidgetTree->ConstructWidget<UBorder>();
		Border->SetBrushColor(FLinearColor(.025f, .045f, .06f, .94f));
		Border->SetPadding(FMargin(18.f, 14.f));
		auto* CanvasSlot = Canvas->AddChildToCanvas(Border);
		CanvasSlot->SetAnchors(FAnchors(.5f, .5f));
		CanvasSlot->SetAlignment(FVector2D(.5f, 0.f));
		CanvasSlot->SetPosition(FVector2D(0.f, 42.f));
		CanvasSlot->SetAutoSize(true);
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
		Controls->SetText(LOCTEXT("Controls", "Left mouse  Place     R  Rotate     F  Next blueprint\nX  Demolish     Z  Undo     B / Esc  Close"));
		Rows->AddChildToVerticalBox(Controls)->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
		Canvas->SetVisibility(ESlateVisibility::HitTestInvisible);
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
	if (GetWidget()) Super::Exit(Event);
}

void UNGBuildHUD::PawnChanged(APawn* Previous, APawn* Current)
{
	if (auto* OldBuilding = Building.Get()) OldBuilding->OnBuildStateChanged.RemoveDynamic(this, &ThisClass::RefreshPanel);
	const auto* Pawn = Cast<ANextgenoneCharacter>(Current);
	Building = Pawn ? Pawn->Building.Get() : nullptr;
	if (auto* NewBuilding = Building.Get()) NewBuilding->OnBuildStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshPanel);
	RefreshPanel();
}

void UNGBuildHUD::RefreshPanel()
{
	const bool bShow = Building.IsValid() && Building->IsBuilding();
	if (bShow && !GetWidget()) Super::Enter();
	else if (!bShow && GetWidget()) Super::Exit(NAME_None);
}

#undef LOCTEXT_NAMESPACE
