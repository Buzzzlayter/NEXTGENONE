#include "Gameplay/UI/NGPowerOverlayWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "GameFramework/Pawn.h"
#include "Gameplay/Character/NGRobotPowerComponent.h"
#include "Style/NGUIStyle.h"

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
	void BuildPowerOverlayTree(UWidgetTree* Tree, UBorder*& OutBatteryBorder, UTextBlock*& OutBatteryText,
		UBorder*& OutWarningBorder, UTextBlock*& OutWarningText,
		const FLinearColor& InFill, const FLinearColor& InBorder, const FLinearColor& InNominal, const FLinearColor& InCritical, float InCornerRadius)
	{
		if (!Tree) return;

		auto* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		Canvas->SetVisibility(ESlateVisibility::HitTestInvisible);
		Tree->RootWidget = Canvas;

		OutBatteryBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BatteryBorder"));
		OutBatteryBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		NGUIStyle::ApplyGlassBorder(OutBatteryBorder, InFill, InBorder, InCornerRadius, NGUIStyle::BorderThickness, FMargin(10.f, 4.f));

		OutBatteryText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BatteryText"));
		OutBatteryText->SetVisibility(ESlateVisibility::HitTestInvisible);
		OutBatteryText->SetFont(NGUIStyle::MakeFont(11, TEXT("Bold")));
		OutBatteryText->SetColorAndOpacity(FSlateColor(InNominal));
		OutBatteryText->SetText(FText::FromString(TEXT("BAT 100%")));
		OutBatteryBorder->SetContent(OutBatteryText);

		auto* BatterySlot = Canvas->AddChildToCanvas(OutBatteryBorder);
		BatterySlot->SetAnchors(FAnchors(1.f, 0.f));
		BatterySlot->SetAlignment(FVector2D(1.f, 0.f));
		BatterySlot->SetPosition(FVector2D(-16.f, 52.f));
		BatterySlot->SetAutoSize(true);

		OutWarningBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("WarningBorder"));
		OutWarningBorder->SetVisibility(ESlateVisibility::Collapsed);
		NGUIStyle::ApplyGlassBorder(OutWarningBorder, FLinearColor(0.28f, 0.04f, 0.04f, 0.88f), InCritical,
			InCornerRadius, 1.5f, FMargin(18.f, 8.f));

		OutWarningText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("WarningText"));
		OutWarningText->SetVisibility(ESlateVisibility::HitTestInvisible);
		OutWarningText->SetFont(NGUIStyle::MakeFont(13, TEXT("Bold")));
		OutWarningText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.86f, 0.82f, 1.f)));
		OutWarningBorder->SetContent(OutWarningText);

		auto* WarningSlot = Canvas->AddChildToCanvas(OutWarningBorder);
		WarningSlot->SetAnchors(FAnchors(0.5f, 0.f));
		WarningSlot->SetAlignment(FVector2D(0.5f, 0.f));
		WarningSlot->SetPosition(FVector2D(0.f, 24.f));
		WarningSlot->SetAutoSize(true);
	}
}

TSharedRef<SWidget> UNGPowerOverlayWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UBorder* BuiltBatBorder = nullptr;
		UTextBlock* BuiltBatText = nullptr;
		UBorder* BuiltWarnBorder = nullptr;
		UTextBlock* BuiltWarnText = nullptr;
		BuildPowerOverlayTree(WidgetTree, BuiltBatBorder, BuiltBatText, BuiltWarnBorder, BuiltWarnText,
			PanelFill, BorderColor, NominalColor, CriticalColor, CornerRadius);
		BatteryBorder = BuiltBatBorder;
		BatteryText = BuiltBatText;
		WarningBorder = BuiltWarnBorder;
		WarningText = BuiltWarnText;
	}
	return Super::RebuildWidget();
}

void UNGPowerOverlayWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (BatteryText && !BatteryText->GetFont().FontObject)
	{
		BatteryText->SetFont(NGUIStyle::MakeFont(FMath::Max(9, FMath::RoundToInt(BatteryText->GetFont().Size)), TEXT("Bold")));
	}
}

void UNGPowerOverlayWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const APawn* Pawn = GetOwningPlayerPawn();
	const UNGRobotPowerComponent* Power = Pawn ? Pawn->FindComponentByClass<UNGRobotPowerComponent>() : nullptr;
	if (!Power)
	{
		if (BatteryBorder) BatteryBorder->SetVisibility(ESlateVisibility::Collapsed);
		if (WarningBorder) WarningBorder->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (BatteryBorder) BatteryBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
	const float EnergyPct = Power->GetEnergyPercent();
	const float HeatPct = Power->GetHeatPercent();
	const int32 Percent = FMath::RoundToInt(EnergyPct * 100.f);
	const int32 HeatPercent = FMath::RoundToInt(HeatPct * 100.f);
	const ENGRobotPowerState State = Power->GetPowerState();
	const bool bCharging = Power->IsCharging();
	const bool bOverheated = Power->IsOverheated();

	const FLinearColor Color = bOverheated ? CriticalColor
		: bCharging ? NominalColor
		: State == ENGRobotPowerState::Nominal ? NominalColor
		: State == ENGRobotPowerState::Low ? LowColor
		: CriticalColor;

	if (BatteryText)
	{
		FString Label = bCharging
			? FString::Printf(TEXT("BAT %d%% [+INDUCTION]"), Percent)
			: FString::Printf(TEXT("BAT %d%%"), Percent);
		if (HeatPercent > 0)
		{
			Label += FString::Printf(TEXT("  |  HEAT %d%%"), HeatPercent);
		}
		BatteryText->SetText(FText::FromString(Label));
		BatteryText->SetColorAndOpacity(FSlateColor(Color));
	}

	if (WarningBorder)
	{
		WarningBorder->SetVisibility(ESlateVisibility::Collapsed);
	}

	OnPowerUpdated(EnergyPct, HeatPct, bCharging, bOverheated, Color);
}

#if WITH_EDITOR
bool UNGPowerOverlayWidget::CreateOrUpdateWidgetBlueprint(const FString& AssetPath)
{
	const FString PackagePath = AssetPath;
	const FString AssetName = FPackageName::GetShortName(PackagePath);
	const FString FolderPath = FPackageName::GetLongPackagePath(PackagePath);

	UWidgetBlueprint* WidgetBP = LoadObject<UWidgetBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName));
	if (!WidgetBP)
	{
		auto* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UNGPowerOverlayWidget::StaticClass();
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
		if (Existing) Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}
	WidgetBP->WidgetTree->RootWidget = nullptr;

	const auto* Defaults = GetDefault<UNGPowerOverlayWidget>();
	UBorder* BuiltBatBorder = nullptr;
	UTextBlock* BuiltBatText = nullptr;
	UBorder* BuiltWarnBorder = nullptr;
	UTextBlock* BuiltWarnText = nullptr;
	BuildPowerOverlayTree(WidgetBP->WidgetTree, BuiltBatBorder, BuiltBatText, BuiltWarnBorder, BuiltWarnText,
		Defaults->PanelFill, Defaults->BorderColor, Defaults->NominalColor, Defaults->CriticalColor, Defaults->CornerRadius);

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
