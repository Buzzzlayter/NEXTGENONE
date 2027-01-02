#include "Gameplay/Player/NGPlayerMapMarkerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Rendering/DrawElements.h"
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
	void BuildPlayerMarkerTree(UWidgetTree* Tree, UBorder*& OutArrowFrame, UImage*& OutDirectionIcon,
		UBorder*& OutLabelFrame, UTextBlock*& OutLabelText,
		const FText& InLabel, const FLinearColor& InAccent, const FLinearColor& InPanelFill, float InCornerRadius)
	{
		if (!Tree) return;

		auto* Column = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RootColumn"));
		Column->SetVisibility(ESlateVisibility::HitTestInvisible);
		Tree->RootWidget = Column;

		auto* ArrowSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ArrowSize"));
		ArrowSize->SetWidthOverride(26.f);
		ArrowSize->SetHeightOverride(26.f);
		if (auto* Slot = Column->AddChildToVerticalBox(ArrowSize))
		{
			Slot->SetHorizontalAlignment(HAlign_Center);
			Slot->SetPadding(FMargin(0.f, 0.f, 0.f, 3.f));
		}

		OutArrowFrame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ArrowFrame"));
		OutArrowFrame->SetHorizontalAlignment(HAlign_Center);
		OutArrowFrame->SetVerticalAlignment(VAlign_Center);
		NGUIStyle::ApplyGlassBorder(OutArrowFrame, InPanelFill, FLinearColor::Transparent, InCornerRadius, 0.f, FMargin(2.f));
		ArrowSize->SetContent(OutArrowFrame);

		OutDirectionIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DirectionIcon"));
		OutDirectionIcon->SetDesiredSizeOverride(FVector2D(20.f, 20.f));
		OutDirectionIcon->SetColorAndOpacity(InAccent);
		FSlateBrush EmptyBrush;
		EmptyBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
		OutDirectionIcon->SetBrush(EmptyBrush);
		OutArrowFrame->SetContent(OutDirectionIcon);

		OutLabelFrame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LabelFrame"));
		OutLabelFrame->SetHorizontalAlignment(HAlign_Center);
		OutLabelFrame->SetVerticalAlignment(VAlign_Center);
		NGUIStyle::ApplyGlassBorder(OutLabelFrame, InPanelFill, FLinearColor::Transparent, InCornerRadius, 0.f, FMargin(7.f, 2.f));
		if (auto* Slot = Column->AddChildToVerticalBox(OutLabelFrame))
		{
			Slot->SetHorizontalAlignment(HAlign_Center);
		}

		OutLabelText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LabelText"));
		OutLabelText->SetText(InLabel);
		OutLabelText->SetFont(NGUIStyle::MakeFont(9, TEXT("Bold")));
		OutLabelText->SetColorAndOpacity(FSlateColor(InAccent));
		OutLabelFrame->SetContent(OutLabelText);
	}
}

TSharedRef<SWidget> UNGPlayerMapMarkerWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UBorder* BuiltArrowFrame = nullptr;
		UImage* BuiltDirectionIcon = nullptr;
		UBorder* BuiltLabelFrame = nullptr;
		UTextBlock* BuiltLabelText = nullptr;
		BuildPlayerMarkerTree(WidgetTree, BuiltArrowFrame, BuiltDirectionIcon, BuiltLabelFrame, BuiltLabelText,
			MarkerLabel, AccentColor, PanelFill, CornerRadius);
		ArrowFrame = BuiltArrowFrame;
		DirectionIcon = BuiltDirectionIcon;
		LabelFrame = BuiltLabelFrame;
		LabelText = BuiltLabelText;
	}
	return Super::RebuildWidget();
}

void UNGPlayerMapMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (LabelText && !LabelText->GetFont().FontObject)
	{
		LabelText->SetFont(NGUIStyle::MakeFont(FMath::Max(8, FMath::RoundToInt(LabelText->GetFont().Size)), TEXT("Bold")));
	}
	if (DirectionIcon)
	{
		DirectionIcon->SetRenderTransformAngle(HeadingDegrees);
	}
	OnPlayerMarkerUpdated(HeadingDegrees, LabelText ? LabelText->GetText() : MarkerLabel);
}

void UNGPlayerMapMarkerWidget::SetHeadingDegrees(float InHeadingDegrees)
{
	if (FMath::IsNearlyEqual(HeadingDegrees, InHeadingDegrees, 0.1f)) return;
	HeadingDegrees = InHeadingDegrees;
	if (DirectionIcon)
	{
		DirectionIcon->SetRenderTransformAngle(HeadingDegrees);
	}
	OnPlayerMarkerUpdated(HeadingDegrees, LabelText ? LabelText->GetText() : MarkerLabel);
}

void UNGPlayerMapMarkerWidget::RefreshVisuals()
{
	if (DirectionIcon)
	{
		DirectionIcon->SetRenderTransformAngle(HeadingDegrees);
	}
	OnPlayerMarkerUpdated(HeadingDegrees, LabelText ? LabelText->GetText() : MarkerLabel);
}

int32 UNGPlayerMapMarkerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const bool bUseFallbackChevron = DirectionIcon && DirectionIcon->GetBrush().DrawAs == ESlateBrushDrawType::NoDrawType;
	if (bUseFallbackChevron && ArrowFrame)
	{
		const FGeometry ArrowGeo = ArrowFrame->GetCachedGeometry();
		const FVector2D LocalSize = ArrowGeo.GetLocalSize();
		if (LocalSize.X > 1.f && LocalSize.Y > 1.f)
		{
			const FVector2D Center = LocalSize * 0.5f;
			const float Rad = FMath::DegreesToRadians(HeadingDegrees - 90.f);
			const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
			const FVector2D Side(-Dir.Y, Dir.X);
			const TArray<FVector2D> Points{
				Center + Dir * 10.f,
				Center - Dir * 6.5f + Side * 6.5f,
				Center - Dir * 2.5f,
				Center - Dir * 6.5f - Side * 6.5f,
				Center + Dir * 10.f
			};
			const FLinearColor Night(0.003f, 0.008f, 0.022f, 1.f);
			FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, ArrowGeo.ToPaintGeometry(), Points, ESlateDrawEffect::None, Night, true, 4.5f);
			FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, ArrowGeo.ToPaintGeometry(), Points, ESlateDrawEffect::None, AccentColor, true, 2.5f);
		}
	}
	return Layer;
}

#if WITH_EDITOR
bool UNGPlayerMapMarkerWidget::CreateOrUpdateMarkerBlueprint(const FString& AssetPath)
{
	const FString PackagePath = AssetPath;
	const FString AssetName = FPackageName::GetShortName(PackagePath);
	const FString FolderPath = FPackageName::GetLongPackagePath(PackagePath);

	UWidgetBlueprint* WidgetBP = LoadObject<UWidgetBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName));
	if (!WidgetBP)
	{
		auto* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UNGPlayerMapMarkerWidget::StaticClass();
		FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
		WidgetBP = Cast<UWidgetBlueprint>(AssetTools.Get().CreateAsset(AssetName, FolderPath, UWidgetBlueprint::StaticClass(), Factory));
	}
	if (!WidgetBP || !WidgetBP->WidgetTree) return false;

	WidgetBP->Modify();
	TArray<UWidget*> ExistingWidgets;
	WidgetBP->WidgetTree->GetAllWidgets(ExistingWidgets);
	for (UWidget* Existing : ExistingWidgets)
	{
		WidgetBP->WidgetTree->RemoveWidget(Existing);
	}
	WidgetBP->WidgetTree->RootWidget = nullptr;

	const auto* Defaults = GetDefault<UNGPlayerMapMarkerWidget>();
	UBorder* BuiltArrowFrame = nullptr;
	UImage* BuiltDirectionIcon = nullptr;
	UBorder* BuiltLabelFrame = nullptr;
	UTextBlock* BuiltLabelText = nullptr;
	BuildPlayerMarkerTree(WidgetBP->WidgetTree, BuiltArrowFrame, BuiltDirectionIcon, BuiltLabelFrame, BuiltLabelText,
		Defaults->MarkerLabel, Defaults->AccentColor, Defaults->PanelFill, Defaults->CornerRadius);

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
