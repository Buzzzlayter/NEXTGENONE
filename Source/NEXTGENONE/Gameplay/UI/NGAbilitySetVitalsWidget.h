#pragma once

#include "Blueprint/UserWidget.h"
#include "Gameplay/Character/NGRobotPowerComponent.h"
#include "NGAbilitySetVitalsWidget.generated.h"

class UAbilitySystemComponent;
class UBorder;
class UImage;
class UTextBlock;
class UWidget;
class APawn;
struct FOnAttributeChangeData;

USTRUCT(BlueprintType)
struct NEXTGENONE_API FNGVitalBarDescriptor
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Vitals") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "Vitals") FText Label;
	UPROPERTY(BlueprintReadOnly, Category = "Vitals") FText Description;
	UPROPERTY(BlueprintReadOnly, Category = "Vitals") float Current = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vitals") float Max = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vitals") float Percent = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vitals") bool bWarning = false;
	UPROPERTY(BlueprintReadOnly, Category = "Vitals") bool bCharging = false;
};

UCLASS(PrioritizeCategories=("Vitals"))
class NEXTGENONE_API UNGAbilitySetVitalsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Vitals")
	void ObservePawn(APawn* Pawn);

	UFUNCTION(BlueprintPure, Category = "Vitals")
	TArray<FNGVitalBarDescriptor> GetVitalBarDescriptors() const;

	UFUNCTION(BlueprintPure, Category = "Vitals")
	FText GetHealthBarLabel() const { return HealthBarLabel; }

	UFUNCTION(BlueprintPure, Category = "Vitals")
	FText GetEnergyBarLabel() const { return EnergyBarLabel; }

	UFUNCTION(BlueprintPure, Category = "Vitals")
	FText GetOverheatBarLabel() const { return OverheatBarLabel; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** When true, drives OuterShieldBar with Energy and InnerShieldBar with Overheat if dedicated EnergyBar/OverheatBar widgets are not bound. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals")
	bool bMapOuterInnerBarsToEnergyAndOverheat = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals|Labels")
	FText HealthBarLabel = NSLOCTEXT("NEXTGENONE", "VitalHealthLabel", "HEALTH");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals|Labels")
	FText HealthBarDescription = NSLOCTEXT("NEXTGENONE", "VitalHealthDesc", "Robot hull integrity (UImage + FillAmount)");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals|Labels")
	FText EnergyBarLabel = NSLOCTEXT("NEXTGENONE", "VitalEnergyLabel", "ENERGY");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals|Labels")
	FText EnergyBarDescription = NSLOCTEXT("NEXTGENONE", "VitalEnergyDesc", "Battery charge for systems & jetpack; recharges inductively near transformers/solar panels");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals|Labels")
	FText OverheatBarLabel = NSLOCTEXT("NEXTGENONE", "VitalOverheatLabel", "OVERHEAT");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Vitals|Labels")
	FText OverheatBarDescription = NSLOCTEXT("NEXTGENONE", "VitalOverheatDesc", "Thermal load from jetpack and heavy exertion; cools down when idle");

	UFUNCTION(BlueprintImplementableEvent, Category = "Vitals")
	void OnVitalsUpdated(float CurrentHealth, float MaxHealth, float CurrentShield, float MaxShield);

	UFUNCTION(BlueprintImplementableEvent, Category = "Vitals")
	void OnPowerUpdated(float CurrentEnergy, float MaxEnergy, bool bIsCharging, ENGRobotPowerState PowerState);

	UFUNCTION(BlueprintImplementableEvent, Category = "Vitals")
	void OnThermalUpdated(float CurrentHeat, float MaxHeat, bool bIsOverheated);

	UFUNCTION(BlueprintImplementableEvent, Category = "Vitals")
	void OnWarningStateChanged(bool bInAnyWarning, bool bInEnergyWarning, bool bInOverheatWarning, bool bInHealthWarning);

private:
	UFUNCTION() void PawnChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION() void HandleEnergyChanged(float Energy, float MaxEnergy);
	UFUNCTION() void HandleHeatChanged(float Heat, float MaxHeat);
	UFUNCTION() void HandlePowerStateChanged(ENGRobotPowerState PreviousState, ENGRobotPowerState NewState);
	void ObserveAbilitySystem(UAbilitySystemComponent* ASC);
	void ObservePowerComponent(UNGRobotPowerComponent* Power);
	void AttributesChanged(const FOnAttributeChangeData& Change);
	void UnbindAttributes();
	void UnbindPower();
	void RefreshBars();
	void EnsureAutoWarningBadge();
	void UpdateWarningVisuals(float DeltaTime);

	TWeakObjectPtr<UAbilitySystemComponent> ObservedASC;
	TWeakObjectPtr<UNGRobotPowerComponent> ObservedPower;
	TWeakObjectPtr<APawn> ExplicitPawn;
	bool bObserveExplicitPawn = false;
	bool bHealthWarning = false;
	bool bEnergyWarning = false;
	bool bEnergyCritical = false;
	bool bOverheatWarning = false;
	bool bLastAnyWarning = false;
	float WarningPulseTime = 0.f;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> HealthBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> OuterShieldBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> InnerShieldBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> EnergyBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> BatteryBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> OverheatBar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HealthLabelText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EnergyLabelText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> OverheatLabelText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> HealthValueText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> EnergyValueText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> OverheatValueText;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> WarningIcon;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> WarningMessageText;
	UPROPERTY(Transient) TObjectPtr<UBorder> AutoWarningBadge;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> AutoWarningText;
};
