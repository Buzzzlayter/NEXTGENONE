#include "Gameplay/Player/NGSolarMapMarkerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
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
	void ApplyTransparentButtonStyle(UButton* Button)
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

	void BuildMarkerWidgetTree(UWidgetTree* Tree,
		UBackgroundBlur*& OutBlur, UButton*& OutButton, UBorder*& OutGlassBorder,
		UBorder*& OutAccentBar, UBorder*& OutIconFrame, UImage*& OutIcon,
		UTextBlock*& OutTitle, UTextBlock*& OutDetail,
		float InBlurStrength, float InCornerRadius,
		const FLinearColor& InNormalFill, const FLinearColor& InNormalBorder)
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

		OutButton = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ClickButton"));
		ApplyTransparentButtonStyle(OutButton);
		if (auto* BtnSlot = Root->AddChildToOverlay(OutButton))
		{
			BtnSlot->SetHorizontalAlignment(HAlign_Fill);
			BtnSlot->SetVerticalAlignment(VAlign_Fill);
		}

		OutGlassBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GlassBorder"));
		NGUIStyle::ApplyGlassBorder(OutGlassBorder, InNormalFill, InNormalBorder, InCornerRadius, NGUIStyle::BorderThickness, FMargin(8.f, 6.f, 12.f, 6.f));
		OutButton->SetContent(OutGlassBorder);

		auto* ContentRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ContentRow"));
		ContentRow->SetVisibility(ESlateVisibility::HitTestInvisible);
		OutGlassBorder->SetContent(ContentRow);

		auto* AccentSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("AccentSize"));
		AccentSize->SetWidthOverride(3.f);
		AccentSize->SetHeightOverride(28.f);
		if (auto* AccentSlot = ContentRow->AddChildToHorizontalBox(AccentSize))
		{
			AccentSlot->SetVerticalAlignment(VAlign_Center);
			AccentSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		}

		OutAccentBar = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("AccentBar"));
		NGUIStyle::ApplyGlassBorder(OutAccentBar, NGUIStyle::AccentWaypoint, FLinearColor::Transparent, 1.5f, 0.f, FMargin(0.f));
		AccentSize->SetContent(OutAccentBar);

		OutIconFrame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("IconFrame"));
		NGUIStyle::ApplyGlassBorder(OutIconFrame, NGUIStyle::SubPanelFill, NGUIStyle::BorderSubtle, NGUIStyle::CardCornerRadius, NGUIStyle::BorderThickness, FMargin(2.f));
		if (auto* IconFrameSlot = ContentRow->AddChildToHorizontalBox(OutIconFrame))
		{
			IconFrameSlot->SetVerticalAlignment(VAlign_Center);
			IconFrameSlot->SetPadding(FMargin(0.f, 0.f, 9.f, 0.f));
		}

		auto* IconSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconSize"));
		IconSize->SetWidthOverride(30.f);
		IconSize->SetHeightOverride(30.f);
		OutIconFrame->SetContent(IconSize);

		OutIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MarkerIcon"));
		IconSize->SetContent(OutIcon);

		auto* TextColumn = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TextColumn"));
		if (auto* TextSlot = ContentRow->AddChildToHorizontalBox(TextColumn))
		{
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}

		OutTitle = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TitleText"));
		OutTitle->SetText(FText::FromString(TEXT("Астероид 01")));
		OutTitle->SetFont(NGUIStyle::MakeFont(10, TEXT("Bold")));
		OutTitle->SetColorAndOpacity(FSlateColor(NGUIStyle::TextPrimary));
		TextColumn->AddChildToVerticalBox(OutTitle)->SetPadding(FMargin(0.f, 0.f, 0.f, 1.f));

		OutDetail = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DetailText"));
		OutDetail->SetText(FText::FromString(TEXT("12.40 км")));
		OutDetail->SetFont(NGUIStyle::MakeFont(9, TEXT("Regular")));
		OutDetail->SetColorAndOpacity(FSlateColor(NGUIStyle::TextSecondary));
		TextColumn->AddChildToVerticalBox(OutDetail);
	}
}

TSharedRef<SWidget> UNGSolarMapMarkerWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UBackgroundBlur* BuiltBlur = nullptr;
		UButton* BuiltButton = nullptr;
		UBorder* BuiltGlass = nullptr;
		UBorder* BuiltAccent = nullptr;
		UBorder* BuiltIconFrame = nullptr;
		UImage* BuiltIcon = nullptr;
		UTextBlock* BuiltTitle = nullptr;
		UTextBlock* BuiltDetail = nullptr;

		BuildMarkerWidgetTree(WidgetTree, BuiltBlur, BuiltButton, BuiltGlass, BuiltAccent, BuiltIconFrame, BuiltIcon, BuiltTitle, BuiltDetail,
			BlurStrength, CornerRadius, NormalFill, NormalBorder);

		BlurBackground = BuiltBlur;
		ClickButton = BuiltButton;
		GlassBorder = BuiltGlass;
		AccentBar = BuiltAccent;
		IconFrame = BuiltIconFrame;
		MarkerIcon = BuiltIcon;
		TitleText = BuiltTitle;
		DetailText = BuiltDetail;
	}
	return Super::RebuildWidget();
}

void UNGSolarMapMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (TitleText && !TitleText->GetFont().HasValidFont())
	{
		TitleText->SetFont(NGUIStyle::MakeFont(10, TEXT("Bold")));
	}
	if (DetailText && !DetailText->GetFont().HasValidFont())
	{
		DetailText->SetFont(NGUIStyle::MakeFont(9, TEXT("Regular")));
	}
	if (ClickButton)
	{
		ApplyTransparentButtonStyle(ClickButton);
		ClickButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
		ClickButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
		ClickButton->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleUnhovered);
	}
	RefreshVisualState();
}

void UNGSolarMapMarkerWidget::SetMarkerData(AActor* InTargetActor, const FText& InTitle, const FText& InDetail,
	UTexture2D* InAtlas, int32 InTileIndex, const FLinearColor& InAccentColor,
	bool bInPlayablePort, bool bInCurrentLocation, bool bInSelected, bool bInUseBlur)
{
	const FString TitleStr = InTitle.ToString();
	const FString DetailStr = InDetail.ToString();
	if (bInitializedData
		&& TargetActor.Get() == InTargetActor
		&& LastTitle == TitleStr
		&& LastDetail == DetailStr
		&& LastTileIndex == InTileIndex
		&& AccentColor.Equals(InAccentColor, 1e-3f)
		&& bIsPlayablePort == bInPlayablePort
		&& bIsCurrentLocation == bInCurrentLocation
		&& bIsSelected == bInSelected
		&& bUseBlur == bInUseBlur)
	{
		return;
	}

	bInitializedData = true;
	TargetActor = InTargetActor;
	LastTitle = TitleStr;
	LastDetail = DetailStr;
	LastTileIndex = InTileIndex;
	AccentColor = InAccentColor;
	bIsPlayablePort = bInPlayablePort;
	bIsCurrentLocation = bInCurrentLocation;
	bIsSelected = bInSelected;
	bUseBlur = bInUseBlur;

	if (TitleText)
	{
		TitleText->SetText(InTitle);
	}
	if (DetailText)
	{
		DetailText->SetText(InDetail);
		DetailText->SetColorAndOpacity(FSlateColor(bInCurrentLocation ? AccentColor : NGUIStyle::TextSecondary));
	}
	if (MarkerIcon)
	{
		if (InAtlas && InTileIndex >= 0 && InTileIndex < 9)
		{
			FSlateBrush Brush;
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Brush.SetResourceObject(InAtlas);
			Brush.ImageSize = FVector2D(30.0, 30.0);
			const FVector2D UV(InTileIndex % 3, InTileIndex / 3);
			Brush.SetUVRegion(FBox2D((UV + FVector2D(0.012)) / 3.0, (UV + FVector2D(0.988)) / 3.0));
			MarkerIcon->SetBrush(Brush);
			MarkerIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			MarkerIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (ClickButton)
	{
		ClickButton->SetVisibility(bInPlayablePort ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);
	}
	RefreshVisualState();
	OnMarkerDataUpdated(InTitle, InDetail, InAccentColor, bInPlayablePort, bInCurrentLocation, bInSelected);
}

void UNGSolarMapMarkerWidget::RefreshVisualState()
{
	if (BlurBackground)
	{
		BlurBackground->SetBlurStrength(bUseBlur ? BlurStrength : 0.f);
		BlurBackground->SetCornerRadius(FVector4(CornerRadius, CornerRadius, CornerRadius, CornerRadius));
		BlurBackground->SetVisibility(bUseBlur ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (GlassBorder)
	{
		const FLinearColor& Fill = bIsSelected ? SelectedFill : (bIsHovered && bIsPlayablePort ? HoverFill : NormalFill);
		const FLinearColor BorderColor = bIsSelected ? AccentColor.CopyWithNewOpacity(0.72f)
			: (bIsHovered && bIsPlayablePort ? HoverBorder : NormalBorder);
		NGUIStyle::ApplyGlassBorder(GlassBorder, Fill, BorderColor, CornerRadius, NGUIStyle::BorderThickness, FMargin(8.f, 6.f, 12.f, 6.f));
	}
	if (AccentBar)
	{
		NGUIStyle::ApplyGlassBorder(AccentBar, AccentColor, FLinearColor::Transparent, 1.5f, 0.f, FMargin(0.f));
	}
}

void UNGSolarMapMarkerWidget::HandleClicked()
{
	if (bIsPlayablePort && TargetActor.IsValid())
	{
		OnMarkerClicked.ExecuteIfBound(TargetActor.Get());
	}
}

void UNGSolarMapMarkerWidget::HandleHovered()
{
	bIsHovered = true;
	RefreshVisualState();
}

void UNGSolarMapMarkerWidget::HandleUnhovered()
{
	bIsHovered = false;
	RefreshVisualState();
}

#if WITH_EDITOR
bool UNGSolarMapMarkerWidget::CreateOrUpdateMarkerBlueprint(const FString& AssetPath)
{
	FString PackagePath = AssetPath;
	FString AssetName = FPackageName::GetShortName(PackagePath);
	FString FolderPath = FPackageName::GetLongPackagePath(PackagePath);

	UWidgetBlueprint* WidgetBP = LoadObject<UWidgetBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName));
	if (!WidgetBP)
	{
		auto* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = UNGSolarMapMarkerWidget::StaticClass();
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

	const auto* Defaults = GetDefault<UNGSolarMapMarkerWidget>();
	UBackgroundBlur* BuiltBlur = nullptr;
	UButton* BuiltButton = nullptr;
	UBorder* BuiltGlass = nullptr;
	UBorder* BuiltAccent = nullptr;
	UBorder* BuiltIconFrame = nullptr;
	UImage* BuiltIcon = nullptr;
	UTextBlock* BuiltTitle = nullptr;
	UTextBlock* BuiltDetail = nullptr;

	BuildMarkerWidgetTree(WidgetBP->WidgetTree, BuiltBlur, BuiltButton, BuiltGlass, BuiltAccent, BuiltIconFrame, BuiltIcon, BuiltTitle, BuiltDetail,
		Defaults->BlurStrength, Defaults->CornerRadius, Defaults->NormalFill, Defaults->NormalBorder);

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
