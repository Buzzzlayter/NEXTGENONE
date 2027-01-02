#include "Gameplay/UI/NGAbilitySetVitalsWidget.h"

#include "AbilitySystem/NGAbilitySystem.h"
#include "AbilitySystemGlobals.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Style/NGUIStyle.h"

namespace
{
	const FName VitalFillParameter(TEXT("FillAmount"));

	void SetBarFill(UImage* Bar, float Fill)
	{
		if (Bar)
			if (auto* Material = Bar->GetDynamicMaterial())
				Material->SetScalarParameterValue(VitalFillParameter, FMath::Clamp(Fill, 0.f, 1.f));
	}
}

void UNGAbilitySetVitalsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (HealthLabelText) HealthLabelText->SetText(HealthBarLabel);
	if (EnergyLabelText) EnergyLabelText->SetText(EnergyBarLabel);
	if (OverheatLabelText) OverheatLabelText->SetText(OverheatBarLabel);
	EnsureAutoWarningBadge();

	if (bObserveExplicitPawn)
	{
		ObserveAbilitySystem(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(ExplicitPawn.Get()));
		ObservePowerComponent(ExplicitPawn.IsValid() ? ExplicitPawn->FindComponentByClass<UNGRobotPowerComponent>() : nullptr);
	}
	else if (auto* Controller = GetOwningPlayer())
	{
		Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::PawnChanged);
		PawnChanged(nullptr, Controller->GetPawn());
	}
}

void UNGAbilitySetVitalsWidget::NativeDestruct()
{
	if (auto* Controller = GetOwningPlayer()) Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::PawnChanged);
	UnbindAttributes();
	UnbindPower();
	Super::NativeDestruct();
}

void UNGAbilitySetVitalsWidget::PawnChanged(APawn*, APawn* NewPawn)
{
	if (bObserveExplicitPawn) return;
	auto* Controller = GetOwningPlayer();
	ObserveAbilitySystem(NewPawn && Controller
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Controller->GetPlayerState<APlayerState>())
		: nullptr);
	ObservePowerComponent(NewPawn ? NewPawn->FindComponentByClass<UNGRobotPowerComponent>() : nullptr);
}

void UNGAbilitySetVitalsWidget::ObservePawn(APawn* Pawn)
{
	if (!bObserveExplicitPawn)
	{
		bObserveExplicitPawn = true;
		if (auto* Controller = GetOwningPlayer())
			Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::PawnChanged);
	}
	ExplicitPawn = Pawn;
	auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
	if (ObservedASC.Get() != ASC) ObserveAbilitySystem(ASC);
	ObservePowerComponent(Pawn ? Pawn->FindComponentByClass<UNGRobotPowerComponent>() : nullptr);
}

void UNGAbilitySetVitalsWidget::ObserveAbilitySystem(UAbilitySystemComponent* ASC)
{
	if (ObservedASC.Get() != ASC)
	{
		UnbindAttributes();
		ObservedASC = ASC;
		if (ASC)
			for (const auto& Attribute : {UNGHealthSet::GetHealthAttribute(), UNGHealthSet::GetMaxHealthAttribute(),
				UNGHealthSet::GetShieldAttribute(), UNGHealthSet::GetMaxShieldAttribute()})
				ASC->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::AttributesChanged);
	}
	RefreshBars();
}

void UNGAbilitySetVitalsWidget::ObservePowerComponent(UNGRobotPowerComponent* Power)
{
	if (ObservedPower.Get() != Power)
	{
		UnbindPower();
		ObservedPower = Power;
		if (Power)
		{
			Power->OnEnergyChanged.AddUniqueDynamic(this, &ThisClass::HandleEnergyChanged);
			Power->OnHeatChanged.AddUniqueDynamic(this, &ThisClass::HandleHeatChanged);
			Power->OnPowerStateChanged.AddUniqueDynamic(this, &ThisClass::HandlePowerStateChanged);
		}
	}
	RefreshBars();
}

void UNGAbilitySetVitalsWidget::UnbindAttributes()
{
	if (auto* ASC = ObservedASC.Get())
		for (const auto& Attribute : {UNGHealthSet::GetHealthAttribute(), UNGHealthSet::GetMaxHealthAttribute(),
			UNGHealthSet::GetShieldAttribute(), UNGHealthSet::GetMaxShieldAttribute()})
			ASC->GetGameplayAttributeValueChangeDelegate(Attribute).RemoveAll(this);
	ObservedASC.Reset();
}

void UNGAbilitySetVitalsWidget::UnbindPower()
{
	if (auto* Power = ObservedPower.Get())
	{
		Power->OnEnergyChanged.RemoveDynamic(this, &ThisClass::HandleEnergyChanged);
		Power->OnHeatChanged.RemoveDynamic(this, &ThisClass::HandleHeatChanged);
		Power->OnPowerStateChanged.RemoveDynamic(this, &ThisClass::HandlePowerStateChanged);
	}
	ObservedPower.Reset();
}

void UNGAbilitySetVitalsWidget::AttributesChanged(const FOnAttributeChangeData&)
{
	RefreshBars();
}

void UNGAbilitySetVitalsWidget::HandleEnergyChanged(float, float)
{
	RefreshBars();
}

void UNGAbilitySetVitalsWidget::HandleHeatChanged(float, float)
{
	RefreshBars();
}

void UNGAbilitySetVitalsWidget::HandlePowerStateChanged(ENGRobotPowerState, ENGRobotPowerState)
{
	RefreshBars();
}

TArray<FNGVitalBarDescriptor> UNGAbilitySetVitalsWidget::GetVitalBarDescriptors() const
{
	const auto* ASC = ObservedASC.Get();
	const auto* HealthSet = ASC ? ASC->GetSet<UNGHealthSet>() : nullptr;
	const float CurrentHealth = HealthSet ? HealthSet->Health.GetCurrentValue() : 0.f;
	const float MaxHealth = HealthSet ? HealthSet->MaxHealth.GetCurrentValue() : 0.f;

	const auto* Power = ObservedPower.Get();
	const float CurrentEnergy = Power ? Power->GetEnergy() : 0.f;
	const float MaxEnergy = Power ? Power->GetMaxEnergy() : 0.f;
	const float CurrentHeat = Power ? Power->GetHeat() : 0.f;
	const float MaxHeat = Power ? Power->GetMaxHeat() : 0.f;
	const bool bPowerWarn = Power && Power->GetPowerState() != ENGRobotPowerState::Nominal;
	const bool bCharging = Power && Power->IsCharging();
	const bool bOverheated = Power && Power->IsOverheated();

	TArray<FNGVitalBarDescriptor> Result;
	Result.Reserve(3);
	Result.Add({
		TEXT("Health"), HealthBarLabel, HealthBarDescription,
		CurrentHealth, MaxHealth, MaxHealth > 0.f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.f, 1.f) : 0.f,
		MaxHealth > 0.f && (CurrentHealth / MaxHealth) <= 0.25f, false
	});
	Result.Add({
		TEXT("Energy"), EnergyBarLabel, EnergyBarDescription,
		CurrentEnergy, MaxEnergy, MaxEnergy > 0.f ? FMath::Clamp(CurrentEnergy / MaxEnergy, 0.f, 1.f) : 0.f,
		bPowerWarn, bCharging
	});
	Result.Add({
		TEXT("Overheat"), OverheatBarLabel, OverheatBarDescription,
		CurrentHeat, MaxHeat, MaxHeat > 0.f ? FMath::Clamp(CurrentHeat / MaxHeat, 0.f, 1.f) : 0.f,
		bOverheated || (MaxHeat > 0.f && (CurrentHeat / MaxHeat) >= 0.75f), false
	});
	return Result;
}

void UNGAbilitySetVitalsWidget::RefreshBars()
{
	const auto* ASC = ObservedASC.Get();
	const auto* HealthSet = ASC ? ASC->GetSet<UNGHealthSet>() : nullptr;
	const float CurrentHealth = HealthSet ? HealthSet->Health.GetCurrentValue() : 0.f;
	const float CurrentShield = HealthSet ? HealthSet->Shield.GetCurrentValue() : 0.f;
	const float MaxHealth = HealthSet ? HealthSet->MaxHealth.GetCurrentValue() : 0.f;
	const float MaxShield = HealthSet ? HealthSet->MaxShield.GetCurrentValue() : 0.f;
	const float HealthFill = MaxHealth > 0.f ? CurrentHealth / MaxHealth : 0.f;

	const auto* Power = ObservedPower.Get();
	const float CurrentEnergy = Power ? Power->GetEnergy() : 0.f;
	const float MaxEnergy = Power ? Power->GetMaxEnergy() : 0.f;
	const float EnergyFill = Power ? Power->GetEnergyPercent() : 0.f;
	const float CurrentHeat = Power ? Power->GetHeat() : 0.f;
	const float MaxHeat = Power ? Power->GetMaxHeat() : 0.f;
	const float HeatFill = Power ? Power->GetHeatPercent() : 0.f;
	const bool bCharging = Power && Power->IsCharging();
	const bool bOverheated = Power && Power->IsOverheated();
	const ENGRobotPowerState State = Power ? Power->GetPowerState() : ENGRobotPowerState::Nominal;

	SetBarFill(HealthBar, HealthFill);
	if (bMapOuterInnerBarsToEnergyAndOverheat && !EnergyBar && !BatteryBar && !OverheatBar)
	{
		SetBarFill(OuterShieldBar, EnergyFill);
		SetBarFill(InnerShieldBar, HeatFill);
	}
	else
	{
		const float ShieldFill = MaxShield > 0.f ? 2.f * CurrentShield / MaxShield : 0.f;
		SetBarFill(OuterShieldBar, ShieldFill - 1.f);
		SetBarFill(InnerShieldBar, ShieldFill);
		SetBarFill(EnergyBar ? EnergyBar : BatteryBar, EnergyFill);
		SetBarFill(OverheatBar, HeatFill);
	}

	if (HealthValueText) HealthValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f / %.0f"), CurrentHealth, MaxHealth)));
	if (EnergyValueText) EnergyValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f%%"), EnergyFill * 100.f)));
	if (OverheatValueText) OverheatValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f%%"), HeatFill * 100.f)));

	OnVitalsUpdated(CurrentHealth, MaxHealth, CurrentShield, MaxShield);
	OnPowerUpdated(CurrentEnergy, MaxEnergy, bCharging, State);
	OnThermalUpdated(CurrentHeat, MaxHeat, bOverheated);

	bHealthWarning = MaxHealth > 0.f && HealthFill <= 0.25f;
	bEnergyWarning = !bCharging && State != ENGRobotPowerState::Nominal;
	bEnergyCritical = !bCharging && (State == ENGRobotPowerState::Critical || State == ENGRobotPowerState::Depleted);
	bOverheatWarning = bOverheated || HeatFill >= 0.75f;

	const bool bAnyWarning = bHealthWarning || bEnergyWarning || bOverheatWarning;
	if (bAnyWarning != bLastAnyWarning)
	{
		bLastAnyWarning = bAnyWarning;
		OnWarningStateChanged(bAnyWarning, bEnergyWarning, bOverheatWarning, bHealthWarning);
	}
	UpdateWarningVisuals(0.f);
}

void UNGAbilitySetVitalsWidget::EnsureAutoWarningBadge()
{
	if (WarningIcon || AutoWarningBadge || !WidgetTree) return;
	UPanelWidget* RootPanel = Cast<UPanelWidget>(WidgetTree->RootWidget);
	if (!RootPanel) return;

	AutoWarningBadge = WidgetTree->ConstructWidget<UBorder>();
	AutoWarningBadge->SetVisibility(ESlateVisibility::Collapsed);
	NGUIStyle::ApplyGlassBorder(AutoWarningBadge, FLinearColor(0.32f, 0.04f, 0.04f, 0.90f), NGUIStyle::StatusWarning,
		NGUIStyle::CardCornerRadius, 1.5f, FMargin(8.f, 3.f));

	AutoWarningText = WidgetTree->ConstructWidget<UTextBlock>();
	AutoWarningText->SetVisibility(ESlateVisibility::HitTestInvisible);
	AutoWarningText->SetFont(NGUIStyle::MakeFont(11, TEXT("Bold")));
	AutoWarningText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.85f, 0.75f, 1.f)));
	AutoWarningText->SetText(FText::FromString(TEXT("! WARNING")));
	AutoWarningBadge->SetContent(AutoWarningText);

	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(RootPanel))
	{
		if (UCanvasPanelSlot* BadgeSlot = Canvas->AddChildToCanvas(AutoWarningBadge))
		{
			BadgeSlot->SetAnchors(FAnchors(0.5f, 0.f));
			BadgeSlot->SetAlignment(FVector2D(0.5f, 1.f));
			BadgeSlot->SetPosition(FVector2D(0.f, -6.f));
			BadgeSlot->SetAutoSize(true);
		}
	}
	else
	{
		RootPanel->AddChild(AutoWarningBadge);
	}
}

void UNGAbilitySetVitalsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bHealthWarning || bEnergyWarning || bOverheatWarning)
	{
		UpdateWarningVisuals(InDeltaTime);
	}
}

void UNGAbilitySetVitalsWidget::UpdateWarningVisuals(float DeltaTime)
{
	const bool bAnyWarning = bHealthWarning || bEnergyWarning || bOverheatWarning;
	const bool bUrgent = bEnergyCritical || bOverheatWarning || bHealthWarning;
	if (bAnyWarning)
	{
		WarningPulseTime += DeltaTime * (bUrgent ? 8.5f : 4.5f);
	}
	else
	{
		WarningPulseTime = 0.f;
	}

	const float PulseAlpha = bAnyWarning ? (0.35f + 0.65f * (0.5f + 0.5f * FMath::Sin(WarningPulseTime))) : 1.f;

	UImage* ActiveEnergyBar = (bMapOuterInnerBarsToEnergyAndOverheat && !EnergyBar && !BatteryBar && !OverheatBar)
		? OuterShieldBar.Get()
		: (EnergyBar ? EnergyBar.Get() : BatteryBar.Get());
	UImage* ActiveOverheatBar = (bMapOuterInnerBarsToEnergyAndOverheat && !EnergyBar && !BatteryBar && !OverheatBar)
		? InnerShieldBar.Get()
		: OverheatBar.Get();

	if (HealthBar) HealthBar->SetRenderOpacity(bHealthWarning ? PulseAlpha : 1.f);
	if (ActiveEnergyBar) ActiveEnergyBar->SetRenderOpacity(bEnergyWarning ? PulseAlpha : 1.f);
	if (ActiveOverheatBar) ActiveOverheatBar->SetRenderOpacity(bOverheatWarning ? PulseAlpha : 1.f);

	const FString WarningStr = bEnergyCritical
		? TEXT("! SHUTDOWN: LOW POWER")
		: bOverheatWarning
		? TEXT("! OVERHEAT")
		: bEnergyWarning
		? TEXT("! LOW BATTERY")
		: bHealthWarning
		? TEXT("! HULL CRITICAL")
		: TEXT("");

	if (WarningIcon)
	{
		WarningIcon->SetVisibility(bAnyWarning ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		WarningIcon->SetRenderOpacity(PulseAlpha);
	}
	if (WarningMessageText)
	{
		WarningMessageText->SetVisibility(bAnyWarning ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		WarningMessageText->SetText(FText::FromString(WarningStr));
		WarningMessageText->SetRenderOpacity(PulseAlpha);
	}
	if (AutoWarningBadge)
	{
		AutoWarningBadge->SetVisibility(bAnyWarning ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		AutoWarningBadge->SetRenderOpacity(PulseAlpha);
		if (AutoWarningText && bAnyWarning)
		{
			AutoWarningText->SetText(FText::FromString(WarningStr));
		}
	}
}
