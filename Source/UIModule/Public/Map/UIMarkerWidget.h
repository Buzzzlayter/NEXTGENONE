#pragma once

#include "Blueprint/UserWidget.h"
#include "Misc/EnumRange.h"
#include "UIMarkerWidget.generated.h"

class APlayerController;
class UCanvasPanel;
class UCanvasPanelSlot;
class UImage;
class UTextBlock;
class UUIMarkerModel;

UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EUIMarkerSurface : uint8
{
	None = 0 UMETA(DisplayName = "None", Hidden),
	Map = 1 UMETA(DisplayName = "Map"),
	World = 2 UMETA(DisplayName = "World Canvas"),
	Minimap = 4 UMETA(DisplayName = "Minimap")
};

ENUM_RANGE_BY_VALUES(EUIMarkerSurface, EUIMarkerSurface::Map, EUIMarkerSurface::World, EUIMarkerSurface::Minimap);

UCLASS(Blueprintable, PrioritizeCategories = ("Marker"))
class UIMODULE_API UUIMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	static UCanvasPanelSlot* Mount(UCanvasPanel* Canvas, APlayerController* Player, UUIMarkerModel* Model, EUIMarkerSurface Surface,
		const FVector2D& Position = FVector2D::ZeroVector, const FVector2D& Alignment = FVector2D(0.5, 0.5));
	static FVector2D GetEdgeAnchor(const FVector2D& ViewPosition);
	void SetMarkerModel(UUIMarkerModel* Model);
	void SetIconAngle(float Angle);

	UFUNCTION(BlueprintCallable, Category = "Marker", meta = (DeterminesOutputType = "ModelClass", DynamicOutputParam = "OutModel", CompactNodeTitle = "GetModel"))
	void GetModel(TSubclassOf<UUIMarkerModel> ModelClass, UUIMarkerModel*& OutModel);

	virtual TOptional<FVector2D> GetOwnMarkerScreenAnchor() const { return {}; }

	virtual bool SupportsSurface(EUIMarkerSurface Surface) const
	{
		return (Surfaces & static_cast<int32>(Surface)) != 0;
	}

protected:
	const UUIMarkerModel* GetMarkerModel() const { return MarkerModel.Get(); }
	UImage* GetMarkerIcon() const { return MarkerIcon.Get(); }
	float GetIconAngle() const { return IconAngle; }
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual FText GetDisplayLabel(const UUIMarkerModel* Model) const;
	void RefreshPresentation();

	UFUNCTION(BlueprintImplementableEvent, Category = "Marker")
	void OnMarkerUpdated();

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MarkerLabel;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Marker", meta = (Bitmask, BitmaskEnum = "/Script/UIModule.EUIMarkerSurface"))
	int32 Surfaces = static_cast<int32>(EUIMarkerSurface::Map)
		| static_cast<int32>(EUIMarkerSurface::World)
		| static_cast<int32>(EUIMarkerSurface::Minimap);

	UPROPERTY(Transient)
	TObjectPtr<UUIMarkerModel> MarkerModel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MarkerIcon;

	float IconAngle = 0.f;
};
