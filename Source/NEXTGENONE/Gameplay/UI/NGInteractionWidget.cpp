#include "Gameplay/UI/NGInteractionWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Pawn.h"
#include "Gameplay/Interaction/NGInteraction.h"
#include "Gameplay/UI/NGInteractionMarkerModel.h"
#include "GameplayTags/NGGameplayTags.h"
#include "Input/NGGameplayInputComponent.h"
#include "Input/NGGameplayInputConfig.h"
#include "Input/PlayerInputSubsystem.h"
#include "Input/UIInputHintWidget.h"
#include "InputAction.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UNGInteractionWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Panel = WidgetTree->ConstructWidget<UBorder>();
		Panel->SetPadding(FMargin(10.f, 5.f));
		Panel->SetBrushColor(FLinearColor(0.025f, 0.025f, 0.025f, 0.9f));
		Panel->SetVisibility(ESlateVisibility::HitTestInvisible);

		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->SetVisibility(ESlateVisibility::HitTestInvisible);
		Panel->SetContent(Row);

		KeyHint = WidgetTree->ConstructWidget<UUIKeyHintWidget>();
		auto* HintSlot = Row->AddChildToHorizontalBox(KeyHint);
		HintSlot->SetVerticalAlignment(VAlign_Center);
		HintSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));

		MarkerLabel = WidgetTree->ConstructWidget<UTextBlock>();
		MarkerLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 14));
		auto* LabelSlot = Row->AddChildToHorizontalBox(MarkerLabel);
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		WidgetTree->RootWidget = Panel;
	}
	return Super::RebuildWidget();
}

void UNGInteractionWidget::NativeConstruct()
{
	Super::NativeConstruct();
	auto* Player = GetOwningLocalPlayer();
	if (!Player) return;
	if (auto* Input = Player->GetSubsystem<UPlayerInputSubsystem>())
		Input->OnInputTypeChanged.AddUniqueDynamic(this, &ThisClass::OnInputTypeChanged);
	if (auto* Enhanced = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		Enhanced->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this, &ThisClass::RefreshPrompt);
}

void UNGInteractionWidget::NativeDestruct()
{
	if (auto* Player = GetOwningLocalPlayer())
	{
		if (auto* Input = Player->GetSubsystem<UPlayerInputSubsystem>())
			Input->OnInputTypeChanged.RemoveDynamic(this, &ThisClass::OnInputTypeChanged);
		if (auto* Enhanced = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			Enhanced->ControlMappingsRebuiltDelegate.RemoveDynamic(this, &ThisClass::RefreshPrompt);
	}
	Super::NativeDestruct();
}

FText UNGInteractionWidget::GetDisplayLabel(const UUIMarkerModel* Model) const
{
	const auto* InteractionModel = Cast<UNGInteractionMarkerModel>(Model);
	auto* Source = Model->GetSourceActor();
	auto* Interactor = GetOwningPlayerPawn();
	if (!InteractionModel || !IsValid(Source) || !Interactor || !Source->Implements<UNGInteractable>())
		return Super::GetDisplayLabel(Model);

	auto Prompt = INGInteractable::Execute_GetInteractionPrompt(Source, Interactor);
	if (Prompt.IsEmptyOrWhitespace()) Prompt = NSLOCTEXT("NEXTGENONE", "InteractionDefaultLabel", "Interact");
	const bool bAvailable = INGInteractable::Execute_CanInteract(Source, Interactor);

	const UInputAction* Action = nullptr;
	if (bAvailable)
	{
		const auto* GameplayInput = Interactor->FindComponentByClass<UNGGameplayInputComponent>();
		const auto* InputConfig = GameplayInput ? GameplayInput->InputConfig.Get() : nullptr;
		Action = InputConfig ? InputConfig->FindAbilityInputAction(TAG_NGInputInteract) : nullptr;
		if (!Action && InputConfig) Action = InputConfig->FindNativeInputAction(TAG_NGInputInteract);
	}
	if (KeyHint)
	{
		if (bAvailable && Action)
		{
			KeyHint->SetInputAction(Action);
			KeyHint->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			KeyHint->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	return InteractionModel->FormatPrompt(Prompt, bAvailable, FKey());
}

void UNGInteractionWidget::RefreshPrompt()
{
	RefreshPresentation();
}

void UNGInteractionWidget::OnInputTypeChanged(EInputType)
{
	RefreshPrompt();
}
