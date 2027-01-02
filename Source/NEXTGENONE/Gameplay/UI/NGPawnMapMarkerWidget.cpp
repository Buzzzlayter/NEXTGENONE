#include "Gameplay/UI/NGPawnMapMarkerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Teams/NGTeamComponent.h"
#include "Map/UIMarkerModel.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#endif

namespace
{
	void BuildPawnMapMarkerTree(UWidgetTree* Tree, UBorder*& OutIconFrame, UImage*& OutMarkerIcon,
		UProgressBar*& OutHealthBar, UBorder*& OutLabelFrame, UTextBlock*& OutLabelText,
		const FLinearColor& InPanelFill, const FLinearColor& InAccent, float InCornerRadius)
	{
		if (!Tree) return;

		auto* Column = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RootColumn"));
		Column->SetVisibility(ESlateVisibility::HitTestInvisible);
		Tree->RootWidget = Column;

		auto* IconSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconSize"));
		IconSize->SetWidthOverride(22.f);
		IconSize->SetHeightOverride(22.f);
		if (auto* IconSlot = Column->AddChildToVerticalBox(IconSize))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Center);
			IconSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
		}

		OutIconFrame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("IconFrame"));
		OutIconFrame->SetHorizontalAlignment(HAlign_Center);
		OutIconFrame->SetVerticalAlignment(VAlign_Center);
		NGUIStyle::ApplyGlassBorder(OutIconFrame, InPanelFill, InAccent.CopyWithNewOpacity(0.75f), InCornerRadius, 1.f, FMargin(2.f));
		IconSize->SetContent(OutIconFrame);

		OutMarkerIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MarkerIcon"));
		OutMarkerIcon->SetDesiredSizeOverride(FVector2D(16.f, 16.f));
		FSlateBrush EmptyBrush;
		EmptyBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
		OutMarkerIcon->SetBrush(EmptyBrush);
		OutIconFrame->SetContent(OutMarkerIcon);

		auto* BarSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("HealthBarSize"));
		BarSize->SetWidthOverride(26.f);
		BarSize->SetHeightOverride(3.f);
		if (auto* BarSlot = Column->AddChildToVerticalBox(BarSize))
		{
			BarSlot->SetHorizontalAlignment(HAlign_Center);
			BarSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
		}

		OutHealthBar = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("HealthBar"));
		OutHealthBar->SetPercent(1.f);
		OutHealthBar->SetFillColorAndOpacity(InAccent);
		FProgressBarStyle BarStyle = OutHealthBar->GetWidgetStyle();
		BarStyle.BackgroundImage = NGUIStyle::MakeGlassBrush(FLinearColor(0.02f, 0.03f, 0.05f, 0.85f), FLinearColor::Transparent, 1.5f, 0.f);
		BarStyle.FillImage = NGUIStyle::MakeGlassBrush(FLinearColor::White, FLinearColor::Transparent, 1.5f, 0.f);
		OutHealthBar->SetWidgetStyle(BarStyle);
		BarSize->SetContent(OutHealthBar);

		OutLabelFrame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LabelFrame"));
		OutLabelFrame->SetHorizontalAlignment(HAlign_Center);
		OutLabelFrame->SetVerticalAlignment(VAlign_Center);
		NGUIStyle::ApplyGlassBorder(OutLabelFrame, InPanelFill, InAccent.CopyWithNewOpacity(0.45f), 5.f, 1.f, FMargin(5.f, 1.f));
		if (auto* LabelSlot = Column->AddChildToVerticalBox(OutLabelFrame))
		{
			LabelSlot->SetHorizontalAlignment(HAlign_Center);
		}

		OutLabelText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("MarkerLabel"));
		OutLabelText->SetFont(NGUIStyle::MakeFont(9, TEXT("Bold")));
		OutLabelText->SetColorAndOpacity(FSlateColor(InAccent));
		OutLabelText->SetText(FText::FromString(TEXT("СОЮЗНИК")));
		OutLabelFrame->SetContent(OutLabelText);
	}
}

TSharedRef<SWidget> UNGPawnMapMarkerWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UBorder* BuiltIconFrame = nullptr;
		UImage* BuiltMarkerIcon = nullptr;
		UProgressBar* BuiltHealthBar = nullptr;
		UBorder* BuiltLabelFrame = nullptr;
		UTextBlock* BuiltLabelText = nullptr;
		BuildPawnMapMarkerTree(WidgetTree, BuiltIconFrame, BuiltMarkerIcon, BuiltHealthBar, BuiltLabelFrame, BuiltLabelText,
			PanelFill, AllyColor, CornerRadius);
		IconFrame = BuiltIconFrame;
		HealthBar = BuiltHealthBar;
		LabelFrame = BuiltLabelFrame;
		MarkerLabel = BuiltLabelText;
	}
	return Super::RebuildWidget();
}

void UNGPawnMapMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (MarkerLabel && !MarkerLabel->GetFont().FontObject)
	{
		MarkerLabel->SetFont(NGUIStyle::MakeFont(FMath::Max(8, FMath::RoundToInt(MarkerLabel->GetFont().Size)), TEXT("Bold")));
	}
	RefreshTacticalMarker();
}

void UNGPawnMapMarkerWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	NextRefresh -= InDeltaTime;
	if (NextRefresh > 0.f) return;
	NextRefresh = 0.2f;
	RefreshTacticalMarker();
}

ENGMapMarkerRelation UNGPawnMapMarkerWidget::ResolveRelation(const APawn* SourcePawn) const
{
	if (!SourcePawn) return ENGMapMarkerRelation::Neutral;
	const APawn* ViewerPawn = GetOwningPlayerPawn();
	if (ViewerPawn && SourcePawn == ViewerPawn) return ENGMapMarkerRelation::Self;
	if (const auto* ViewerTeam = UNGTeamComponent::Find(ViewerPawn))
	{
		const ETeamAttitude::Type Attitude = ViewerTeam->GetAttitudeTowards(SourcePawn);
		if (Attitude == ETeamAttitude::Friendly) return ENGMapMarkerRelation::Ally;
		if (Attitude == ETeamAttitude::Hostile) return ENGMapMarkerRelation::Enemy;
	}
	return ENGMapMarkerRelation::Neutral;
}

FLinearColor UNGPawnMapMarkerWidget::GetColorForRelation(ENGMapMarkerRelation Relation) const
{
	switch (Relation)
	{
	case ENGMapMarkerRelation::Self: return SelfColor;
	case ENGMapMarkerRelation::Ally: return AllyColor;
	case ENGMapMarkerRelation::Enemy: return EnemyColor;
	default: return NeutralColor;
	}
}

FText UNGPawnMapMarkerWidget::GetCallsignForRelation(ENGMapMarkerRelation Relation, const APawn* SourcePawn) const
{
	if (Relation == ENGMapMarkerRelation::Self) return SelfLabel;
	if (Relation == ENGMapMarkerRelation::Ally)
	{
		if (const auto* PS = SourcePawn ? SourcePawn->GetPlayerState() : nullptr; PS && !PS->IsABot())
		{
			const FString Name = PS->GetPlayerName();
			if (!Name.IsEmpty()) return FText::AsCultureInvariant(Name);
		}
		return AllyLabel;
	}
	if (Relation == ENGMapMarkerRelation::Enemy) return EnemyLabel;
	return NeutralLabel;
}

FText UNGPawnMapMarkerWidget::GetDisplayLabel(const UUIMarkerModel* Model) const
{
	const APawn* SourcePawn = Model ? Cast<APawn>(Model->GetSourceActor()) : nullptr;
	return GetCallsignForRelation(ResolveRelation(SourcePawn), SourcePawn);
}

void UNGPawnMapMarkerWidget::RefreshTacticalMarker()
{
	const UUIMarkerModel* Model = GetMarkerModel();
	const APawn* SourcePawn = Model ? Cast<APawn>(Model->GetSourceActor()) : nullptr;
	const ENGMapMarkerRelation Relation = ResolveRelation(SourcePawn);

	if (Relation == ENGMapMarkerRelation::Self && bHideSelfOnMap)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (GetVisibility() == ESlateVisibility::Collapsed)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	float HealthPct = 1.f;
	if (const auto* Character = Cast<ANextgenoneCharacter>(SourcePawn))
	{
		const float MaxHp = FMath::Max(1.f, Character->GetMaxHealth());
		HealthPct = FMath::Clamp(Character->GetHealth() / MaxHp, 0.f, 1.f);
	}

	const bool bRelationChanged = !bInitializedRelation || CurrentRelation != Relation;
	const bool bHealthChanged = !FMath::IsNearlyEqual(LastHealthPct, HealthPct, 0.01f);
	if (!bRelationChanged && !bHealthChanged) return;

	bInitializedRelation = true;
	CurrentRelation = Relation;
	LastHealthPct = HealthPct;
	CurrentAccent = GetColorForRelation(Relation);

	if (IconFrame)
	{
		NGUIStyle::ApplyGlassBorder(IconFrame, PanelFill, CurrentAccent.CopyWithNewOpacity(0.78f), CornerRadius, 1.f, IconFrame->GetPadding());
	}
	if (LabelFrame)
	{
		NGUIStyle::ApplyGlassBorder(LabelFrame, PanelFill, CurrentAccent.CopyWithNewOpacity(0.45f), 5.f, 1.f, LabelFrame->GetPadding());
	}
	const FText Callsign = GetCallsignForRelation(Relation, SourcePawn);
	if (MarkerLabel)
	{
		MarkerLabel->SetText(Callsign);
		MarkerLabel->SetColorAndOpacity(FSlateColor(CurrentAccent));
		MarkerLabel->SetVisibility(Callsign.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (HealthBar)
	{
		const bool bShowBar = bShowMicroHealthBar && SourcePawn != nullptr && HealthPct < 0.995f;
		HealthBar->SetVisibility(bShowBar ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		HealthBar->SetPercent(HealthPct);
		HealthBar->SetFillColorAndOpacity(CurrentAccent);
	}

	OnRelationUpdated(Relation, Callsign, HealthPct, CurrentAccent);
}

int32 UNGPawnMapMarkerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const UImage* Icon = GetMarkerIcon();
	const bool bUseFallbackGlyph = Icon && Icon->GetBrush().DrawAs == ESlateBrushDrawType::NoDrawType;
	if (bUseFallbackGlyph && IconFrame)
	{
		const FGeometry Geo = IconFrame->GetCachedGeometry();
		const FVector2D LocalSize = Geo.GetLocalSize();
		if (LocalSize.X > 1.f && LocalSize.Y > 1.f)
		{
			const FVector2D Center = LocalSize * 0.5f;
			const float Rad = FMath::DegreesToRadians(GetIconAngle() - 90.f);
			const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
			const FVector2D Side(-Dir.Y, Dir.X);
			const FLinearColor Outline(0.003f, 0.008f, 0.022f, 1.f);
			if (CurrentRelation == ENGMapMarkerRelation::Enemy)
			{
				const TArray<FVector2D> Diamond{
					Center + Dir * 7.f,
					Center + Side * 5.5f,
					Center - Dir * 7.f,
					Center - Side * 5.5f,
					Center + Dir * 7.f
				};
				FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, Geo.ToPaintGeometry(), Diamond, ESlateDrawEffect::None, Outline, true, 3.8f);
				FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, Geo.ToPaintGeometry(), Diamond, ESlateDrawEffect::None, CurrentAccent, true, 2.0f);
			}
			else
			{
				const TArray<FVector2D> Chevron{
					Center + Dir * 7.5f,
					Center - Dir * 5.f + Side * 5.5f,
					Center - Dir * 2.f,
					Center - Dir * 5.f - Side * 5.5f,
					Center + Dir * 7.5f
				};
				FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, Geo.ToPaintGeometry(), Chevron, ESlateDrawEffect::None, Outline, true, 3.8f);
				FSlateDrawElement::MakeLines(OutDrawElements, ++Layer, Geo.ToPaintGeometry(), Chevron, ESlateDrawEffect::None, CurrentAccent, true, 2.0f);
			}
		}
	}
	return Layer;
}

#if WITH_EDITOR
bool UNGPawnMapMarkerWidget::CreateOrUpdateMarkerBlueprint(const FString& AssetPath)
{
	const FString PackagePath = AssetPath;
	const FString AssetName = FPackageName::GetShortName(PackagePath);
	const FString FolderPath = FPackageName::GetLongPackagePath(PackagePath);

	UWidgetBlueprint* WidgetBP = LoadObject<UWidgetBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName));
	if (!WidgetBP)
	{
		auto* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UNGPawnMapMarkerWidget::StaticClass();
		FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
		WidgetBP = Cast<UWidgetBlueprint>(AssetTools.Get().CreateAsset(AssetName, FolderPath, UWidgetBlueprint::StaticClass(), Factory));
	}
	if (!WidgetBP || !WidgetBP->WidgetTree) return false;

	WidgetBP->Modify();
	if (WidgetBP->ParentClass != UNGPawnMapMarkerWidget::StaticClass())
	{
		WidgetBP->ParentClass = UNGPawnMapMarkerWidget::StaticClass();
		FBlueprintEditorUtils::RefreshAllNodes(WidgetBP);
	}

	TArray<UWidget*> ExistingWidgets;
	WidgetBP->WidgetTree->GetAllWidgets(ExistingWidgets);
	for (UWidget* Existing : ExistingWidgets)
	{
		WidgetBP->WidgetTree->RemoveWidget(Existing);
		if (Existing)
		{
			Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
	}
	WidgetBP->WidgetTree->RootWidget = nullptr;

	const auto* Defaults = GetDefault<UNGPawnMapMarkerWidget>();
	UBorder* BuiltIconFrame = nullptr;
	UImage* BuiltMarkerIcon = nullptr;
	UProgressBar* BuiltHealthBar = nullptr;
	UBorder* BuiltLabelFrame = nullptr;
	UTextBlock* BuiltLabelText = nullptr;
	BuildPawnMapMarkerTree(WidgetBP->WidgetTree, BuiltIconFrame, BuiltMarkerIcon, BuiltHealthBar, BuiltLabelFrame, BuiltLabelText,
		Defaults->PanelFill, Defaults->AllyColor, Defaults->CornerRadius);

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
