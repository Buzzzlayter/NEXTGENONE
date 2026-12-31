#include "Input/UIInputHintWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Input/PlayerInputSubsystem.h"
#include "InputAction.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "UIInputHint"

FText UUIKeyHintWidget::FormatKeyLabel(const FKey& Key)
{
	if (!Key.IsValid()) return FText::GetEmpty();

	if (Key == EKeys::LeftMouseButton) return LOCTEXT("LMB", "LMB");
	if (Key == EKeys::RightMouseButton) return LOCTEXT("RMB", "RMB");
	if (Key == EKeys::MiddleMouseButton) return LOCTEXT("MMB", "MMB");
	if (Key == EKeys::MouseWheelAxis) return LOCTEXT("Wheel", "Wheel");
	if (Key == EKeys::MouseScrollUp) return LOCTEXT("WheelUp", "Wheel+");
	if (Key == EKeys::MouseScrollDown) return LOCTEXT("WheelDown", "Wheel-");
	if (Key == EKeys::PageUp) return LOCTEXT("PgUp", "PgUp");
	if (Key == EKeys::PageDown) return LOCTEXT("PgDn", "PgDn");
	if (Key == EKeys::LeftShift || Key == EKeys::RightShift) return LOCTEXT("Shift", "Shift");
	if (Key == EKeys::LeftControl || Key == EKeys::RightControl) return LOCTEXT("Ctrl", "Ctrl");
	if (Key == EKeys::LeftAlt || Key == EKeys::RightAlt) return LOCTEXT("Alt", "Alt");
	if (Key == EKeys::SpaceBar) return LOCTEXT("Space", "Space");
	if (Key == EKeys::Escape) return LOCTEXT("Esc", "Esc");
	if (Key == EKeys::BackSpace) return LOCTEXT("Bksp", "Bksp");

	if (Key == EKeys::Gamepad_LeftTrigger) return LOCTEXT("LT", "LT");
	if (Key == EKeys::Gamepad_RightTrigger) return LOCTEXT("RT", "RT");
	if (Key == EKeys::Gamepad_LeftShoulder) return LOCTEXT("LB", "LB");
	if (Key == EKeys::Gamepad_RightShoulder) return LOCTEXT("RB", "RB");
	if (Key == EKeys::Gamepad_LeftThumbstick) return LOCTEXT("LS", "LS");
	if (Key == EKeys::Gamepad_RightThumbstick) return LOCTEXT("RS", "RS");
	if (Key == EKeys::Gamepad_FaceButton_Bottom) return LOCTEXT("PadA", "A");
	if (Key == EKeys::Gamepad_FaceButton_Right) return LOCTEXT("PadB", "B");
	if (Key == EKeys::Gamepad_FaceButton_Left) return LOCTEXT("PadX", "X");
	if (Key == EKeys::Gamepad_FaceButton_Top) return LOCTEXT("PadY", "Y");
	if (Key == EKeys::Gamepad_DPad_Up) return LOCTEXT("DPadUp", "D-Up");
	if (Key == EKeys::Gamepad_DPad_Down) return LOCTEXT("DPadDown", "D-Down");
	if (Key == EKeys::Gamepad_DPad_Left) return LOCTEXT("DPadLeft", "D-Left");
	if (Key == EKeys::Gamepad_DPad_Right) return LOCTEXT("DPadRight", "D-Right");
	if (Key == EKeys::Gamepad_Special_Left) return LOCTEXT("View", "View");
	if (Key == EKeys::Gamepad_Special_Right) return LOCTEXT("Menu", "Menu");

	return Key.GetDisplayName(false);
}

void UUIKeyHintWidget::SetHint(const FUIInputHintEntry& InHint)
{
	bUseDirectKey = false;
	bUseCustomText = false;
	Hint = InHint;
	RefreshHint();
}

void UUIKeyHintWidget::SetInputAction(const UInputAction* InAction, FText InLabel)
{
	FUIInputHintEntry Entry;
	Entry.Action = InAction;
	Entry.Label = MoveTemp(InLabel);
	SetHint(Entry);
}

void UUIKeyHintWidget::SetKey(FKey InKey, FText InLabel)
{
	SetDeviceKeys(InKey, InKey, MoveTemp(InLabel));
}

void UUIKeyHintWidget::SetDeviceKeys(FKey InKeyboardKey, FKey InGamepadKey, FText InLabel)
{
	bUseDirectKey = true;
	bUseCustomText = false;
	DirectKeyboardKey = InKeyboardKey;
	DirectGamepadKey = InGamepadKey;
	Hint.Label = MoveTemp(InLabel);
	RefreshHint();
}

void UUIKeyHintWidget::SetCustomKeyText(FText InKeyText, FText InLabel)
{
	bUseCustomText = true;
	CustomKeyText = MoveTemp(InKeyText);
	Hint.Label = MoveTemp(InLabel);
	RefreshHint();
}

TSharedRef<SWidget> UUIKeyHintWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = Row;

		KeyBorder = WidgetTree->ConstructWidget<UBorder>();
		KeyBorder->SetBrushColor(FLinearColor(0.08f, 0.11f, 0.15f, 0.95f));
		KeyBorder->SetPadding(FMargin(7.f, 2.f));
		auto* BorderSlot = Row->AddChildToHorizontalBox(KeyBorder);
		BorderSlot->SetVerticalAlignment(VAlign_Center);

		KeyText = WidgetTree->ConstructWidget<UTextBlock>();
		KeyText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11));
		KeyText->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.96f, 1.f)));
		KeyBorder->SetContent(KeyText);

		ActionLabel = WidgetTree->ConstructWidget<UTextBlock>();
		ActionLabel->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 11));
		ActionLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.76f, 0.84f, 0.9f)));
		auto* LabelSlot = Row->AddChildToHorizontalBox(ActionLabel);
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(5.f, 0.f, 0.f, 0.f));
	}
	return Super::RebuildWidget();
}

void UUIKeyHintWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BindInputDelegates();
	RefreshHint();
}

void UUIKeyHintWidget::NativeDestruct()
{
	UnbindInputDelegates();
	Super::NativeDestruct();
}

void UUIKeyHintWidget::BindInputDelegates()
{
	auto* Player = GetOwningLocalPlayer();
	if (!Player) return;
	if (auto* Input = Player->GetSubsystem<UPlayerInputSubsystem>())
	{
		Input->OnInputTypeChanged.AddUniqueDynamic(this, &ThisClass::HandleInputTypeChanged);
	}
	if (auto* Enhanced = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		Enhanced->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this, &ThisClass::HandleControlMappingsRebuilt);
	}
}

void UUIKeyHintWidget::UnbindInputDelegates()
{
	auto* Player = GetOwningLocalPlayer();
	if (!Player) return;
	if (auto* Input = Player->GetSubsystem<UPlayerInputSubsystem>())
	{
		Input->OnInputTypeChanged.RemoveDynamic(this, &ThisClass::HandleInputTypeChanged);
	}
	if (auto* Enhanced = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		Enhanced->ControlMappingsRebuiltDelegate.RemoveDynamic(this, &ThisClass::HandleControlMappingsRebuilt);
	}
}

void UUIKeyHintWidget::HandleInputTypeChanged(EInputType)
{
	RefreshHint();
}

void UUIKeyHintWidget::HandleControlMappingsRebuilt()
{
	RefreshHint();
}

FKey UUIKeyHintWidget::ResolveActionKey(const UInputAction* Action, const FKey& Fallback, bool bGamepad) const
{
	if (Action)
	{
		if (const auto* Player = GetOwningLocalPlayer())
		{
			if (const auto* Enhanced = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				const TArray<FKey> Keys = Enhanced->QueryKeysMappedToAction(Action);
				if (const FKey* Match = Keys.FindByPredicate([bGamepad](const FKey& Candidate)
				{
					return Candidate.IsValid() && Candidate.IsGamepadKey() == bGamepad;
				}))
				{
					return *Match;
				}
			}
		}
	}
	return Fallback;
}

void UUIKeyHintWidget::RefreshHint()
{
	const auto* Input = UPlayerInputSubsystem::GetInputSubsystem(this);
	const bool bGamepad = Input && Input->IsGamepad();

	FKey PrimaryKey;
	FText DisplayKeyText;
	if (bUseCustomText)
	{
		DisplayKeyText = CustomKeyText;
	}
	else if (bUseDirectKey)
	{
		PrimaryKey = bGamepad ? DirectGamepadKey : DirectKeyboardKey;
		DisplayKeyText = FormatKeyLabel(PrimaryKey);
	}
	else
	{
		const FKey& Fallback = bGamepad ? Hint.GamepadFallbackKey : Hint.KeyboardFallbackKey;
		PrimaryKey = ResolveActionKey(Hint.Action, Fallback, bGamepad);
		const FKey SecondaryKey = Hint.SecondaryAction ? ResolveActionKey(Hint.SecondaryAction, FKey(), bGamepad) : FKey();
		const FKey ModifierKey = Hint.ModifierAction ? ResolveActionKey(Hint.ModifierAction, FKey(), bGamepad) : FKey();

		if (PrimaryKey.IsValid())
		{
			DisplayKeyText = FormatKeyLabel(PrimaryKey);
			if (SecondaryKey.IsValid() && SecondaryKey != PrimaryKey)
			{
				DisplayKeyText = FText::Format(LOCTEXT("PairedKeys", "{0}/{1}"), DisplayKeyText, FormatKeyLabel(SecondaryKey));
			}
			if (ModifierKey.IsValid())
			{
				DisplayKeyText = FText::Format(LOCTEXT("ModifiedKey", "{0} + {1}"), FormatKeyLabel(ModifierKey), DisplayKeyText);
			}
		}
	}

	const bool bHasKey = !DisplayKeyText.IsEmpty();
	if (Hint.bHideIfUnbound && !bHasKey)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (GetVisibility() == ESlateVisibility::Collapsed)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (KeyBorder)
	{
		KeyBorder->SetVisibility(bHasKey ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		KeyBorder->SetBrushColor(bGamepad
			? FLinearColor(0.08f, 0.16f, 0.2f, 0.96f)
			: FLinearColor(0.09f, 0.11f, 0.14f, 0.96f));
	}
	if (KeyText)
	{
		KeyText->SetText(DisplayKeyText);
	}
	if (ActionLabel)
	{
		const bool bHasLabel = !Hint.Label.IsEmptyOrWhitespace();
		ActionLabel->SetText(Hint.Label);
		ActionLabel->SetVisibility(bHasLabel ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	OnHintUpdated(PrimaryKey, DisplayKeyText, bGamepad);
}

TSharedRef<SWidget> UUIInputHintsWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BackgroundBorder = WidgetTree->ConstructWidget<UBorder>();
		BackgroundBorder->SetBrushColor(FLinearColor(0.02f, 0.035f, 0.05f, 0.85f));
		BackgroundBorder->SetPadding(FMargin(10.f, 6.f));
		BackgroundBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = BackgroundBorder;

		FallbackWrapBox = WidgetTree->ConstructWidget<UWrapBox>();
		FallbackWrapBox->SetInnerSlotPadding(FVector2D(12.f, 4.f));
		FallbackWrapBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		BackgroundBorder->SetContent(FallbackWrapBox);
		HintsContainer = FallbackWrapBox;
	}
	return Super::RebuildWidget();
}

void UUIInputHintsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshHints();
}

void UUIInputHintsWidget::SetHints(const TArray<FUIInputHintEntry>& InHints)
{
	Hints = InHints;
	RefreshHints();
}

void UUIInputHintsWidget::SetHintWidgetClass(TSubclassOf<UUIKeyHintWidget> InHintWidgetClass)
{
	HintWidgetClass = InHintWidgetClass;
	RefreshHints();
}

void UUIInputHintsWidget::RefreshHints()
{
	UPanelWidget* Container = HintsContainer ? HintsContainer.Get() : FallbackWrapBox.Get();
	if (!Container) return;

	Container->ClearChildren();
	UClass* ItemClass = HintWidgetClass ? HintWidgetClass.Get() : UUIKeyHintWidget::StaticClass();

	for (const FUIInputHintEntry& Entry : Hints)
	{
		UUIKeyHintWidget* Item = CreateWidget<UUIKeyHintWidget>(this, ItemClass);
		if (!Item) continue;
		Item->SetHint(Entry);
		if (UPanelSlot* PanelSlot = Container->AddChild(Item))
		{
			if (auto* WrapSlot = Cast<UWrapBoxSlot>(PanelSlot))
			{
				WrapSlot->SetVerticalAlignment(VAlign_Center);
			}
			else if (auto* HBoxSlot = Cast<UHorizontalBoxSlot>(PanelSlot))
			{
				HBoxSlot->SetVerticalAlignment(VAlign_Center);
				HBoxSlot->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
			}
		}
	}
}

UUIInputHintsMounterComponent::UUIInputHintsMounterComponent()
{
	WidgetClass = UUIInputHintsWidget::StaticClass();
}

void UUIInputHintsMounterComponent::Enter()
{
	Super::Enter();
	if (auto* HintsWidget = Cast<UUIInputHintsWidget>(GetWidget()))
	{
		if (HintWidgetClass)
		{
			HintsWidget->SetHintWidgetClass(HintWidgetClass);
		}
		HintsWidget->SetHints(Hints);
	}
}

#undef LOCTEXT_NAMESPACE
