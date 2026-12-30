#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/UIWidgetMounterComponent.h"
#include "NGBuildHUD.generated.h"

class UTextBlock;
class UNGBuildComponent;

UCLASS()
class NEXTGENONE_API UNGBuildPanel : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
	UPROPERTY(Transient) TObjectPtr<UTextBlock> BlueprintText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PlacementText;
};

UCLASS(EditInlineNew, DisplayName="Construction Panel")
class NEXTGENONE_API UNGBuildHUD : public UUIWidgetMounterComponent
{
	GENERATED_BODY()

public:
	UNGBuildHUD();
	virtual void Enter() override;
	virtual void Exit(FName Event) override;

private:
	UFUNCTION() void PawnChanged(APawn* Previous, APawn* Current);
	UFUNCTION() void RefreshPanel();
	TWeakObjectPtr<APlayerController> BoundController;
	TWeakObjectPtr<UNGBuildComponent> Building;
};
