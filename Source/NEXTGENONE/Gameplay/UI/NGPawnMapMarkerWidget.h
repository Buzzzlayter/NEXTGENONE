#pragma once

#include "Map/UIMarkerWidget.h"
#include "Style/NGUIStyle.h"
#include "NGPawnMapMarkerWidget.generated.h"

class UBorder;
class UProgressBar;

UENUM(BlueprintType)
enum class ENGMapMarkerRelation : uint8
{
	Self,
	Ally,
	Enemy,
	Neutral
};

/**
 * Compact tactical map marker for characters (Self, Allies, Enemies).
 * Clean dark-glass icon badge + directional chevron/diamond + optional micro health bar + callsign pill.
 */
UCLASS(Blueprintable, BlueprintType, PrioritizeCategories = ("Map Marker", "Style"), meta = (DisplayName = "NG Pawn Map Marker"))
class NEXTGENONE_API UNGPawnMapMarkerWidget : public UUIMarkerWidget
{
	GENERATED_BODY()

public:
	virtual bool SupportsSurface(EUIMarkerSurface Surface) const override
	{
		return Surface == EUIMarkerSurface::Map || Surface == EUIMarkerSurface::Minimap;
	}

	UFUNCTION(BlueprintPure, Category = "Map Marker")
	ENGMapMarkerRelation GetRelation() const { return CurrentRelation; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Marker")
	FText SelfLabel = FText::FromString(TEXT("ВЫ"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Marker")
	FText AllyLabel = FText::FromString(TEXT("СОЮЗНИК"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Marker")
	FText EnemyLabel = FText::FromString(TEXT("ВРАГ"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Marker")
	FText NeutralLabel = FText::FromString(TEXT("ЦЕЛЬ"));

	/** Hide the local player's marker on the map when WBP_SolarPlayerMarker already renders it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Marker")
	bool bHideSelfOnMap = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Map Marker")
	bool bShowMicroHealthBar = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor SelfColor = FLinearColor(0.12f, 0.88f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor AllyColor = FLinearColor(0.24f, 0.92f, 0.62f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor EnemyColor = FLinearColor(1.f, 0.30f, 0.28f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NeutralColor = FLinearColor(0.98f, 0.74f, 0.38f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor PanelFill = FLinearColor(0.005f, 0.013f, 0.029f, 0.92f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	float CornerRadius = 6.f;

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "Map Marker|Editor")
	static bool CreateOrUpdateMarkerBlueprint(const FString& AssetPath = TEXT("/Game/Gameplay/UI/Markers/WBP_MarkerPlayer"));
#endif

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FText GetDisplayLabel(const UUIMarkerModel* Model) const override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Map Marker")
	void OnRelationUpdated(ENGMapMarkerRelation Relation, const FText& Callsign, float HealthPercent, FLinearColor AccentColor);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> IconFrame;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> LabelFrame;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;

private:
	ENGMapMarkerRelation ResolveRelation(const APawn* SourcePawn) const;
	FLinearColor GetColorForRelation(ENGMapMarkerRelation Relation) const;
	FText GetCallsignForRelation(ENGMapMarkerRelation Relation, const APawn* SourcePawn) const;
	void RefreshTacticalMarker();

	ENGMapMarkerRelation CurrentRelation = ENGMapMarkerRelation::Neutral;
	FLinearColor CurrentAccent = FLinearColor(0.98f, 0.74f, 0.38f, 1.f);
	float NextRefresh = 0.f;
	float LastHealthPct = -1.f;
	bool bInitializedRelation = false;
};
