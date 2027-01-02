#include "Style/UIActionButtonWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#endif

namespace
{
	void ApplyTransparentButton(UButton* Button)
	{
		if (!Button) return;
		FButtonStyle Style = Button->GetStyle();
		FSlateBrush Empty;
		Empty.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Normal = Empty;
		Style.Hovered = Empty;
		Style.Pressed = Empty;
		Style.Disabled = Empty;
		Style.NormalPadding = FMargin(0.f);
		Style.PressedPadding = FMargin(0.f);
		Button->SetStyle(Style);
		Button->SetBackgroundColor(FLinearColor::White);
	}

	void BuildButtonTree(UWidgetTree* Tree, UBackgroundBlur*& OutBlur, UButton*& OutButton,
		UBorder*& OutBorder, UTextBlock*& OutText,
		float InBlurStrength, float InCornerRadius,
		const FLinearColor& InFill, const FLinearColor& InBorderColor,
		const FLinearColor& InTextColor, const FText& InLabel)
	{
		if (!Tree) return;

		auto* Root = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RootOverlay"));
		Tree->RootWidget = Root;

		OutBlur = Tree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass(), TEXT("BlurBackground"));
		OutBlur->SetBlurStrength(InBlurStrength);
		OutBlur->SetCornerRadius(FVector4(InCornerRadius, InCornerRadius, InCornerRadius, InCornerRadius));
		OutBlur->SetApplyAlphaToBlur(true);
		OutBlur->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (auto* BlurSlot = Root->AddChildToOverlay(OutBlur))
		{
			BlurSlot->SetHorizontalAlignment(HAlign_Fill);
			BlurSlot->SetVerticalAlignment(VAlign_Fill);
		}

		OutButton = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ActionButton"));
		ApplyTransparentButton(OutButton);
		if (auto* BtnSlot = Root->AddChildToOverlay(OutButton))
		{
			BtnSlot->SetHorizontalAlignment(HAlign_Fill);
			BtnSlot->SetVerticalAlignment(VAlign_Fill);
		}

		OutBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ButtonBorder"));
		OutBorder->SetHorizontalAlignment(HAlign_Center);
		OutBorder->SetVerticalAlignment(VAlign_Center);
		NGUIStyle::ApplyGlassBorder(OutBorder, InFill, InBorderColor, InCornerRadius, NGUIStyle::BorderThickness, FMargin(12.f, 6.f));
		OutButton->SetContent(OutBorder);

		OutText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ButtonText"));
		OutText->SetVisibility(ESlateVisibility::HitTestInvisible);
		OutText->SetFont(NGUIStyle::MakeFont(12, TEXT("Bold")));
		OutText->SetColorAndOpacity(FSlateColor(InTextColor));
		OutText->SetText(InLabel.IsEmpty() ? FText::FromString(TEXT("Button")) : InLabel);
		OutBorder->SetContent(OutText);
	}
}

TSharedRef<SWidget> UUIActionButtonWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UBackgroundBlur* BuiltBlur = nullptr;
		UButton* BuiltButton = nullptr;
		UBorder* BuiltBorder = nullptr;
		UTextBlock* BuiltText = nullptr;
		BuildButtonTree(WidgetTree, BuiltBlur, BuiltButton, BuiltBorder, BuiltText,
			BlurStrength, CornerRadius, bAccentStyle ? AccentFill : NormalFill,
			bAccentStyle ? AccentBorder : NormalBorder,
			bAccentStyle ? AccentTextColor : NormalTextColor, ButtonLabel);
		BlurBackground = BuiltBlur;
		ActionButton = BuiltButton;
		ButtonBorder = BuiltBorder;
		ButtonText = BuiltText;
	}
	return Super::RebuildWidget();
}

void UUIActionButtonWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (ButtonText)
	{
		if (!ButtonText->GetFont().FontObject)
		{
			ButtonText->SetFont(NGUIStyle::MakeFont(FMath::Max(10, FMath::RoundToInt(ButtonText->GetFont().Size)), TEXT("Bold")));
		}
		if (!ButtonLabel.IsEmpty())
		{
			ButtonText->SetText(ButtonLabel);
		}
	}
	RefreshVisualState();
}

void UUIActionButtonWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ActionButton)
	{
		ActionButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
		ActionButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
		ActionButton->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleUnhovered);
		ActionButton->OnPressed.AddUniqueDynamic(this, &ThisClass::HandlePressed);
		ActionButton->OnReleased.AddUniqueDynamic(this, &ThisClass::HandleReleased);
	}
	if (ButtonText)
	{
		if (!ButtonText->GetFont().FontObject)
		{
			ButtonText->SetFont(NGUIStyle::MakeFont(FMath::Max(10, FMath::RoundToInt(ButtonText->GetFont().Size)), TEXT("Bold")));
		}
		if (!ButtonLabel.IsEmpty())
		{
			ButtonText->SetText(ButtonLabel);
		}
	}
	RefreshVisualState();
}

void UUIActionButtonWidget::SetButtonLabel(const FText& InLabel)
{
	ButtonLabel = InLabel;
	if (ButtonText)
	{
		ButtonText->SetText(ButtonLabel);
	}
}

void UUIActionButtonWidget::SetAccentStyle(bool bInAccent)
{
	if (bAccentStyle == bInAccent) return;
	bAccentStyle = bInAccent;
	RefreshVisualState();
}

void UUIActionButtonWidget::RefreshVisualState()
{
	if (bUseStyleColors)
	{
		if (BlurBackground)
		{
			BlurBackground->SetBlurStrength(BlurStrength);
			BlurBackground->SetCornerRadius(FVector4(CornerRadius, CornerRadius, CornerRadius, CornerRadius));
		}
		if (ButtonBorder)
		{
			const FLinearColor Fill = bAccentStyle
				? (bPressed ? AccentFill * 0.85f : (bHovered ? AccentFill * 1.08f : AccentFill))
				: (bPressed ? PressedFill : (bHovered ? HoverFill : NormalFill));
			const FLinearColor BorderColor = bAccentStyle ? AccentBorder : (bHovered ? HoverBorder : NormalBorder);
			NGUIStyle::ApplyGlassBorder(ButtonBorder, Fill, BorderColor, CornerRadius, NGUIStyle::BorderThickness, ButtonBorder->GetPadding());
		}
		if (ButtonText)
		{
			ButtonText->SetColorAndOpacity(FSlateColor(bAccentStyle ? AccentTextColor : NormalTextColor));
		}
	}
	OnButtonStyleUpdated(bHovered, bPressed, bAccentStyle);
}

void UUIActionButtonWidget::HandleClicked()
{
	OnClickedNative.ExecuteIfBound();
	OnButtonClicked.Broadcast();
}

void UUIActionButtonWidget::HandleHovered()
{
	bHovered = true;
	RefreshVisualState();
}

void UUIActionButtonWidget::HandleUnhovered()
{
	bHovered = false;
	bPressed = false;
	RefreshVisualState();
}

void UUIActionButtonWidget::HandlePressed()
{
	bPressed = true;
	RefreshVisualState();
}

void UUIActionButtonWidget::HandleReleased()
{
	bPressed = false;
	RefreshVisualState();
}

#if WITH_EDITOR
bool UUIActionButtonWidget::CreateOrUpdateButtonBlueprint(const FString& AssetPath, TSubclassOf<UUIActionButtonWidget> ParentClass)
{
	const FString PackagePath = AssetPath;
	const FString AssetName = FPackageName::GetShortName(PackagePath);
	const FString FolderPath = FPackageName::GetLongPackagePath(PackagePath);
	UClass* ResolvedParent = ParentClass ? ParentClass.Get() : UUIActionButtonWidget::StaticClass();

	UWidgetBlueprint* WidgetBP = LoadObject<UWidgetBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName));
	if (!WidgetBP)
	{
		auto* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = ResolvedParent;
		FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
		WidgetBP = Cast<UWidgetBlueprint>(AssetTools.Get().CreateAsset(AssetName, FolderPath, UWidgetBlueprint::StaticClass(), Factory));
	}
	if (!WidgetBP || !WidgetBP->WidgetTree) return false;

	WidgetBP->Modify();
	if (ResolvedParent == UUIActionButtonWidget::StaticClass())
	{
		TArray<UWidget*> ExistingWidgets;
		WidgetBP->WidgetTree->GetAllWidgets(ExistingWidgets);
		for (UWidget* Existing : ExistingWidgets)
		{
			WidgetBP->WidgetTree->RemoveWidget(Existing);
		}
		WidgetBP->WidgetTree->RootWidget = nullptr;

		const auto* Defaults = GetDefault<UUIActionButtonWidget>();
		UBackgroundBlur* BuiltBlur = nullptr;
		UButton* BuiltButton = nullptr;
		UBorder* BuiltBorder = nullptr;
		UTextBlock* BuiltText = nullptr;
		BuildButtonTree(WidgetBP->WidgetTree, BuiltBlur, BuiltButton, BuiltBorder, BuiltText,
			Defaults->BlurStrength, Defaults->CornerRadius, Defaults->NormalFill,
			Defaults->NormalBorder, Defaults->NormalTextColor, FText::FromString(TEXT("Button")));
	}

	FKismetEditorUtilities::CompileBlueprint(WidgetBP);
	WidgetBP->MarkPackageDirty();

	UPackage* Package = WidgetBP->GetOutermost();
	FAssetRegistryModule::AssetCreated(WidgetBP);
	const FString PackageFilename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	return UPackage::SavePackage(Package, WidgetBP, *PackageFilename, SaveArgs);
}
#endif
