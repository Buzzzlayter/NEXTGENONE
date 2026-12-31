#pragma once

#include "Input/InputData.h"
#include "Map/UIMarkerWidget.h"
#include "NGInteractionWidget.generated.h"

class UUIKeyHintWidget;

UCLASS()
class UNGInteractionWidget : public UUIMarkerWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FText GetDisplayLabel(const UUIMarkerModel* Model) const override;

private:
	UFUNCTION()
	void RefreshPrompt();

	UFUNCTION()
	void OnInputTypeChanged(EInputType InputType);

	UPROPERTY(Transient)
	TObjectPtr<UUIKeyHintWidget> KeyHint;
};
