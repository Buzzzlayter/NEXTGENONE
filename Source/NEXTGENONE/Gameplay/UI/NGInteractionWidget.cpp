#include "Gameplay/UI/NGInteractionWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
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

		MarkerLabel = WidgetTree->ConstructWidget<UTextBlock>();
		MarkerLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 14));
		Panel->SetContent(MarkerLabel);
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

	FKey MappedKey;
	if (auto* Player = GetOwningLocalPlayer(); Player && bAvailable)
	{
		const auto* GameplayInput = Interactor->FindComponentByClass<UNGGameplayInputComponent>();
		const auto* InputConfig = GameplayInput ? GameplayInput->InputConfig.Get() : nullptr;
		const auto* Action = InputConfig ? InputConfig->FindAbilityInputAction(TAG_NGInputInteract) : nullptr;
		if (!Action && InputConfig) Action = InputConfig->FindNativeInputAction(TAG_NGInputInteract);
		const auto* Enhanced = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
		if (Action && Enhanced)
		{
			const auto* Input = Player->GetSubsystem<UPlayerInputSubsystem>();
			const bool bGamepad = Input && Input->IsGamepad();
			const auto Keys = Enhanced->QueryKeysMappedToAction(Action);
			if (const auto* Key = Keys.FindByPredicate([bGamepad](const FKey& Candidate) { return Candidate.IsGamepadKey() == bGamepad; }))
				MappedKey = *Key;
		}
	}
	return InteractionModel->FormatPrompt(Prompt, bAvailable, MappedKey);
}

void UNGInteractionWidget::RefreshPrompt()
{
	RefreshPresentation();
}

void UNGInteractionWidget::OnInputTypeChanged(EInputType)
{
	RefreshPrompt();
}
