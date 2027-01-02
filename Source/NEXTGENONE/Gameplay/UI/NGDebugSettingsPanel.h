#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "NGDebugSettingsPanel.generated.h"
class UCheckBox;
class UTextBlock;
class UALSDebugComponent;
UCLASS(Blueprintable)
class NEXTGENONE_API UNGDebugSettingsPanel : public UUserWidget
{
	GENERATED_BODY()
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& Geometry,float Delta) override;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UCheckBox> View;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UCheckBox> Traces;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UCheckBox> Shapes;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UCheckBox> Layers;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> Info;
private:
	float RefreshDelay=0.f;
	UALSDebugComponent* GetDebug() const;
	void Refresh();
	UFUNCTION() void ViewChanged(bool bValue);
	UFUNCTION() void TracesChanged(bool bValue);
	UFUNCTION() void ShapesChanged(bool bValue);
	UFUNCTION() void LayersChanged(bool bValue);
};
