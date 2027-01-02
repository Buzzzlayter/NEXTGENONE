#include "Gameplay/UI/NGFpsOverlayWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "HAL/IConsoleManager.h"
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
	constexpr TCHAR ShowFpsCVarName[] = TEXT("ng.UI.ShowFPS");
	TAutoConsoleVariable<int32> CVarShowFps(
		ShowFpsCVarName,
		1,
		TEXT("Show top-right FPS counter overlay (0 = hidden, 1 = visible)"),
		ECVF_Default);

	void BuildFpsOverlayTree(UWidgetTree* Tree, UBorder*& OutBorder, UTextBlock*& OutText,
		const FLinearColor& InFill, const FLinearColor& InBorder, const FLinearColor& InGoodColor, float InCornerRadius)
	{
		if (!Tree) return;

		auto* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		Canvas->SetVisibility(ESlateVisibility::HitTestInvisible);
		Tree->RootWidget = Canvas;

		OutBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("FrameBorder"));
		OutBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
		NGUIStyle::ApplyGlassBorder(OutBorder, InFill, InBorder, InCornerRadius, NGUIStyle::BorderThickness, FMargin(10.f, 4.f));

		OutText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("FpsText"));
		OutText->SetVisibility(ESlateVisibility::HitTestInvisible);
		OutText->SetFont(NGUIStyle::MakeFont(11, TEXT("Bold")));
		OutText->SetColorAndOpacity(FSlateColor(InGoodColor));
		OutText->SetText(FText::FromString(TEXT("-- FPS")));
		OutBorder->SetContent(OutText);

		auto* CanvasSlot = Canvas->AddChildToCanvas(OutBorder);
		CanvasSlot->SetAnchors(FAnchors(1.f, 0.f));
		CanvasSlot->SetAlignment(FVector2D(1.f, 0.f));
		CanvasSlot->SetPosition(FVector2D(-16.f, 16.f));
		CanvasSlot->SetAutoSize(true);
	}
}

TSharedRef<SWidget> UNGFpsOverlayWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UBorder* BuiltBorder = nullptr;
		UTextBlock* BuiltText = nullptr;
		BuildFpsOverlayTree(WidgetTree, BuiltBorder, BuiltText, PanelFill, BorderColor, GoodColor, CornerRadius);
		FrameBorder = BuiltBorder;
		FpsText = BuiltText;
	}
	return Super::RebuildWidget();
}

void UNGFpsOverlayWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (FpsText && !FpsText->GetFont().FontObject)
	{
		FpsText->SetFont(NGUIStyle::MakeFont(FMath::Max(9, FMath::RoundToInt(FpsText->GetFont().Size)), TEXT("Bold")));
	}
}

void UNGFpsOverlayWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const IConsoleVariable* ShowVar = IConsoleManager::Get().FindConsoleVariable(ShowFpsCVarName);
	const bool bVisible = !ShowVar || ShowVar->GetInt() != 0;
	if (FrameBorder)
	{
		const ESlateVisibility Desired = bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (FrameBorder->GetVisibility() != Desired)
		{
			FrameBorder->SetVisibility(Desired);
		}
	}
	if (!bVisible || !FpsText) return;

	const float ClampedDelta = FMath::Clamp(InDeltaTime, 0.0005f, 0.5f);
	SmoothedFrameTime = FMath::Lerp(SmoothedFrameTime, ClampedDelta, 0.15f);
	RefreshAccum += ClampedDelta;
	if (RefreshAccum < 0.2f) return;
	RefreshAccum = 0.f;

	const int32 Fps = FMath::RoundToInt(1.f / FMath::Max(SmoothedFrameTime, 0.0005f));
	if (Fps == LastDisplayedFps) return;
	LastDisplayedFps = Fps;

	const float FrameMs = SmoothedFrameTime * 1000.f;
	FpsText->SetText(FText::FromString(FString::Printf(TEXT("%d FPS  %.1f ms"), Fps, FrameMs)));

	const FLinearColor Color = Fps >= 55 ? GoodColor : (Fps >= 30 ? MediumColor : LowColor);
	FpsText->SetColorAndOpacity(FSlateColor(Color));
	OnFpsUpdated(Fps, FrameMs, Color);
}

#if WITH_EDITOR
bool UNGFpsOverlayWidget::CreateOrUpdateWidgetBlueprint(const FString& AssetPath)
{
	const FString PackagePath = AssetPath;
	const FString AssetName = FPackageName::GetShortName(PackagePath);
	const FString FolderPath = FPackageName::GetLongPackagePath(PackagePath);

	UWidgetBlueprint* WidgetBP = LoadObject<UWidgetBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName));
	if (!WidgetBP)
	{
		auto* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UNGFpsOverlayWidget::StaticClass();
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

	const auto* Defaults = GetDefault<UNGFpsOverlayWidget>();
	UBorder* BuiltBorder = nullptr;
	UTextBlock* BuiltText = nullptr;
	BuildFpsOverlayTree(WidgetBP->WidgetTree, BuiltBorder, BuiltText,
		Defaults->PanelFill, Defaults->BorderColor, Defaults->GoodColor, Defaults->CornerRadius);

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
