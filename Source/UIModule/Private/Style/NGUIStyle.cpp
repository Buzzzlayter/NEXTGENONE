#include "Style/NGUIStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "Engine/Font.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace NGUIStyle
{
	FSlateFontInfo MakeFont(int32 Size, FName Typeface)
	{
		static TWeakObjectPtr<const UObject> CachedFont;
		if (!CachedFont.IsValid())
		{
			if (const UTextBlock* DefaultText = GetDefault<UTextBlock>())
			{
				CachedFont = DefaultText->GetFont().FontObject;
			}
			if (!CachedFont.IsValid())
			{
				CachedFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
			}
		}
		if (const UObject* FontAsset = CachedFont.Get())
		{
			return FSlateFontInfo(FontAsset, static_cast<float>(Size), Typeface);
		}
		return FCoreStyle::GetDefaultFontStyle(Typeface, Size);
	}

	FSlateBrush MakeGlassBrush(const FLinearColor& Fill, const FLinearColor& Border, float CornerRadius, float BorderWidth)
	{
		return FSlateRoundedBoxBrush(Fill, CornerRadius, Border, BorderWidth);
	}

	void ApplyGlassBorder(UBorder* Border, const FLinearColor& Fill, const FLinearColor& BorderColor,
		float CornerRadius, float BorderWidth, FMargin Padding)
	{
		if (!Border) return;
		Border->SetBrush(MakeGlassBrush(Fill, BorderColor, CornerRadius, BorderWidth));
		Border->SetBrushColor(FLinearColor::White);
		Border->SetPadding(Padding);
	}

	UOverlay* WrapInBlurredGlassPanel(UWidgetTree* Tree, UWidget* Content, FMargin Padding,
		float BlurStrength, float CornerRadius, const FLinearColor& Fill, const FLinearColor& BorderColor, UBorder** OutBorder)
	{
		if (!Tree) return nullptr;
		auto* Container = Tree->ConstructWidget<UOverlay>();

		auto* Blur = Tree->ConstructWidget<UBackgroundBlur>();
		Blur->SetBlurStrength(BlurStrength);
		Blur->SetCornerRadius(FVector4(CornerRadius, CornerRadius, CornerRadius, CornerRadius));
		Blur->SetApplyAlphaToBlur(true);
		Blur->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (auto* BlurSlot = Container->AddChildToOverlay(Blur))
		{
			BlurSlot->SetHorizontalAlignment(HAlign_Fill);
			BlurSlot->SetVerticalAlignment(VAlign_Fill);
		}

		auto* Border = Tree->ConstructWidget<UBorder>();
		ApplyGlassBorder(Border, Fill, BorderColor, CornerRadius, BorderThickness, Padding);
		if (Content)
		{
			Border->SetContent(Content);
		}
		if (auto* BorderSlot = Container->AddChildToOverlay(Border))
		{
			BorderSlot->SetHorizontalAlignment(HAlign_Fill);
			BorderSlot->SetVerticalAlignment(VAlign_Fill);
		}

		if (OutBorder)
		{
			*OutBorder = Border;
		}
		return Container;
	}

	void StyleGlassButton(UButton* Button, bool bActive, float CornerRadius, FMargin ContentPadding)
	{
		if (!Button) return;
		FButtonStyle Style = Button->GetStyle();
		const FLinearColor& BaseFill = bActive ? ButtonActiveFill : ButtonFill;
		const FLinearColor& BaseBorder = bActive ? BorderSelected : BorderSubtle;
		Style.Normal = MakeGlassBrush(BaseFill, BaseBorder, CornerRadius, BorderThickness);
		Style.Hovered = MakeGlassBrush(ButtonHoverFill, BorderHover, CornerRadius, BorderThickness);
		Style.Pressed = MakeGlassBrush(ButtonPressedFill, BorderSelected, CornerRadius, BorderThickness);
		Style.Disabled = MakeGlassBrush(FLinearColor(0.01f, 0.01f, 0.012f, 0.35f), FLinearColor(1.f, 1.f, 1.f, 0.06f), CornerRadius, BorderThickness);
		Style.NormalPadding = ContentPadding;
		Style.PressedPadding = ContentPadding;
		Button->SetStyle(Style);
		Button->SetBackgroundColor(FLinearColor::White);
	}

	void StyleGlassSearchBox(UEditableTextBox* TextBox, float CornerRadius)
	{
		if (!TextBox) return;
		FEditableTextBoxStyle Style = TextBox->WidgetStyle;
		Style.BackgroundImageNormal = MakeGlassBrush(SubPanelFill, BorderSubtle, CornerRadius, BorderThickness);
		Style.BackgroundImageHovered = MakeGlassBrush(CardHoverFill, BorderHover, CornerRadius, BorderThickness);
		Style.BackgroundImageFocused = MakeGlassBrush(CardSelectedFill, BorderSelected, CornerRadius, BorderThickness);
		Style.BackgroundImageReadOnly = MakeGlassBrush(SubPanelFill, BorderSubtle, CornerRadius, BorderThickness);
		Style.ForegroundColor = FSlateColor(TextPrimary);
		Style.FocusedForegroundColor = FSlateColor(TextPrimary);
		Style.ReadOnlyForegroundColor = FSlateColor(TextSecondary);
		Style.Padding = FMargin(10.f, 6.f);
		Style.TextStyle.Font = MakeFont(11, TEXT("Regular"));
		Style.TextStyle.ColorAndOpacity = FSlateColor(TextPrimary);
		TextBox->WidgetStyle = Style;
	}

	void DrawBlurredGlassBox(FSlateWindowElementList& Out, int32& Layer, const FGeometry& ParentGeo,
		const FVector2D& Pos, const FVector2D& Extent, const FLinearColor& Fill, const FLinearColor& Border,
		float CornerRadius, float BlurStrength, float BorderWidth)
	{
		if (Extent.X <= 1.0 || Extent.Y <= 1.0) return;

		const FGeometry BoxGeo = ParentGeo.MakeChild(Extent, FSlateLayoutTransform(Pos));
		if (BlurStrength > 0.f)
		{
			const FSlateRect RenderRect = BoxGeo.GetRenderBoundingRect();
			int32 RTWidth = FMath::RoundToInt(RenderRect.GetSize().X);
			int32 RTHeight = FMath::RoundToInt(RenderRect.GetSize().Y);
			int32 KernelSize = FMath::Clamp(FMath::RoundToInt(BlurStrength * 3.f), 3, 255);
			if ((KernelSize & 1) == 0) ++KernelSize;
			const int32 Downsample = KernelSize > 9 ? (KernelSize >= 64 ? (KernelSize >= 96 ? 4 : 3) : 2) : 0;
			float EffectiveStrength = FMath::Max(0.5f, BlurStrength);
			if (Downsample > 0)
			{
				RTWidth = FMath::DivideAndRoundUp(RTWidth, Downsample);
				RTHeight = FMath::DivideAndRoundUp(RTHeight, Downsample);
				EffectiveStrength /= static_cast<float>(Downsample);
			}
			if (RTWidth > 0 && RTHeight > 0)
			{
				const FPaintGeometry BlurGeo(RenderRect.GetTopLeft(), RenderRect.GetSize(), BoxGeo.GetAccumulatedLayoutTransform().GetScale());
				const float ScaledRadius = CornerRadius * BoxGeo.Scale;
				Out.PushClip(FSlateClippingZone(BoxGeo));
				FSlateDrawElement::MakePostProcessBlur(
					Out,
					++Layer,
					BlurGeo,
					FVector4f(static_cast<float>(KernelSize), EffectiveStrength, static_cast<float>(RTWidth), static_cast<float>(RTHeight)),
					Downsample,
					FVector4f(ScaledRadius, ScaledRadius, ScaledRadius, ScaledRadius));
				Out.PopClip();
			}
		}

		const FSlateRoundedBoxBrush GlassBrush(Fill, CornerRadius, Border, BorderWidth);
		FSlateDrawElement::MakeBox(Out, ++Layer, BoxGeo.ToPaintGeometry(), &GlassBrush, ESlateDrawEffect::None, Fill);
	}
}
