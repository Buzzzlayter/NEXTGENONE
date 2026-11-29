#include "Gameplay/UI/NGInteractionMarkerModel.h"

#include "Gameplay/UI/NGInteractionWidget.h"

UNGInteractionMarkerModel::UNGInteractionMarkerModel()
{
	WorldVisibility.VisibilityRadius = 350.f;
	WidgetClass = UNGInteractionWidget::StaticClass();
}

FText UNGInteractionMarkerModel::FormatPrompt_Implementation(const FText& Prompt, bool bAvailable, const FKey& MappedKey) const
{
	if (!bAvailable)
		return FText::Format(NSLOCTEXT("NEXTGENONE", "InteractionPromptUnavailable", "{0} (unavailable)"), Prompt);
	if (MappedKey.IsValid())
		return FText::Format(NSLOCTEXT("NEXTGENONE", "InteractionMarkerKeyPrompt", "[{0}] {1}"), MappedKey.GetDisplayName(false), Prompt);
	return Prompt;
}
