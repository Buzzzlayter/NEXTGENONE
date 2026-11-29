#pragma once

#include "InputCoreTypes.h"
#include "Map/UIMarkerModel.h"
#include "NGInteractionMarkerModel.generated.h"

UCLASS(Blueprintable)
class UNGInteractionMarkerModel : public UUIMarkerModel
{
	GENERATED_BODY()

public:
	UNGInteractionMarkerModel();
	virtual bool ShouldReplicateMarker() const override { return false; }

	UFUNCTION(BlueprintNativeEvent, Category = "Marker")
	FText FormatPrompt(const FText& Prompt, bool bAvailable, const FKey& MappedKey) const;
};
