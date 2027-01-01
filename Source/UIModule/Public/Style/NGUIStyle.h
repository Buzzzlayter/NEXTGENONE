#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Margin.h"
#include "Styling/SlateBrush.h"

class FSlateWindowElementList;
class UBorder;
class UButton;
class UEditableTextBox;
class UOverlay;
class UWidget;
class UWidgetTree;
struct FGeometry;

namespace NGUIStyle
{
	inline constexpr float PanelBlurStrength = 6.f;
	inline constexpr float CardBlurStrength = 5.f;
	inline constexpr float PanelCornerRadius = 8.f;
	inline constexpr float CardCornerRadius = 6.f;
	inline constexpr float ButtonCornerRadius = 5.f;
	inline constexpr float KeycapCornerRadius = 4.f;
	inline constexpr float BorderThickness = 1.f;

	inline const FLinearColor BackdropDimFill(0.004f, 0.004f, 0.006f, 0.42f);
	inline const FLinearColor PanelFill(0.010f, 0.010f, 0.013f, 0.64f);
	inline const FLinearColor SubPanelFill(0.014f, 0.014f, 0.018f, 0.48f);
	inline const FLinearColor CardFill(0.014f, 0.014f, 0.017f, 0.54f);
	inline const FLinearColor CardHoverFill(0.065f, 0.068f, 0.078f, 0.72f);
	inline const FLinearColor CardSelectedFill(0.11f, 0.115f, 0.13f, 0.80f);
	inline const FLinearColor ButtonFill(0.018f, 0.018f, 0.022f, 0.58f);
	inline const FLinearColor ButtonHoverFill(0.08f, 0.085f, 0.095f, 0.76f);
	inline const FLinearColor ButtonPressedFill(0.14f, 0.145f, 0.16f, 0.84f);
	inline const FLinearColor ButtonActiveFill(0.14f, 0.15f, 0.17f, 0.82f);
	inline const FLinearColor KeycapFill(0.02f, 0.02f, 0.025f, 0.72f);

	inline const FLinearColor BorderSubtle(1.f, 1.f, 1.f, 0.14f);
	inline const FLinearColor BorderHover(1.f, 1.f, 1.f, 0.36f);
	inline const FLinearColor BorderSelected(1.f, 1.f, 1.f, 0.68f);

	inline const FLinearColor TextPrimary(0.95f, 0.96f, 0.98f, 1.f);
	inline const FLinearColor TextSecondary(0.70f, 0.72f, 0.76f, 0.94f);
	inline const FLinearColor TextMuted(0.50f, 0.52f, 0.56f, 0.86f);
	inline const FLinearColor StatusPositive(0.46f, 0.92f, 0.76f, 1.f);
	inline const FLinearColor StatusWarning(1.f, 0.56f, 0.40f, 1.f);

	inline const FLinearColor AccentCurrent(0.48f, 0.88f, 1.f, 0.95f);
	inline const FLinearColor AccentWaypoint(0.98f, 0.74f, 0.38f, 0.95f);
	inline const FLinearColor AccentCelestial(0.72f, 0.80f, 0.92f, 0.88f);

	UIMODULE_API FSlateFontInfo MakeFont(int32 Size, FName Typeface = TEXT("Regular"));

	UIMODULE_API FSlateBrush MakeGlassBrush(const FLinearColor& Fill, const FLinearColor& Border,
		float CornerRadius = CardCornerRadius, float BorderWidth = BorderThickness);

	UIMODULE_API void ApplyGlassBorder(UBorder* Border, const FLinearColor& Fill, const FLinearColor& BorderColor,
		float CornerRadius = PanelCornerRadius, float BorderWidth = BorderThickness, FMargin Padding = FMargin(14.f, 12.f));

	UIMODULE_API UOverlay* WrapInBlurredGlassPanel(UWidgetTree* Tree, UWidget* Content, FMargin Padding = FMargin(16.f, 14.f),
		float BlurStrength = PanelBlurStrength, float CornerRadius = PanelCornerRadius,
		const FLinearColor& Fill = PanelFill, const FLinearColor& BorderColor = BorderSubtle, UBorder** OutBorder = nullptr);

	UIMODULE_API void StyleGlassButton(UButton* Button, bool bActive = false, float CornerRadius = ButtonCornerRadius,
		FMargin ContentPadding = FMargin(12.f, 6.f));

	UIMODULE_API void StyleGlassSearchBox(UEditableTextBox* TextBox, float CornerRadius = ButtonCornerRadius);

	UIMODULE_API void DrawBlurredGlassBox(FSlateWindowElementList& Out, int32& Layer, const FGeometry& ParentGeo,
		const FVector2D& Pos, const FVector2D& Extent, const FLinearColor& Fill = PanelFill,
		const FLinearColor& Border = BorderSubtle, float CornerRadius = CardCornerRadius,
		float BlurStrength = CardBlurStrength, float BorderWidth = BorderThickness);
}
