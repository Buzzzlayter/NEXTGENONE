#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Inventory/NGInventoryItemInstance.h"
#include "NGRobotPowerComponent.generated.h"

class UNGInventoryItemDefinition;

UENUM(BlueprintType)
enum class ENGRobotPowerState : uint8
{
	Nominal,
	Low,
	Critical,
	Depleted
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FNGEnergyChanged, float, Energy, float, MaxEnergy);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FNGHeatChanged, float, Heat, float, MaxHeat);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FNGPowerStateChanged, ENGRobotPowerState, PreviousState, ENGRobotPowerState, NewState);

UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent))
class NEXTGENONE_API UNGRobotPowerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UNGRobotPowerComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Power", meta=(ClampMin="1.0"))
	float MaxEnergy = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Power", meta=(ClampMin="0.0"))
	float IdleDrainPerSecond = 0.22f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Power", meta=(ClampMin="0.0"))
	float MoveDrainPerSecond = 0.55f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Power", meta=(ClampMin="0.0"))
	float JetpackDrainPerSecond = 2.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Power", meta=(ClampMin="0.05", ClampMax="0.9"))
	float LowPowerThreshold = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Power", meta=(ClampMin="0.01", ClampMax="0.5"))
	float CriticalPowerThreshold = 0.10f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Power", meta=(ClampMin="0.1", ClampMax="1.0"))
	float DepletedSpeedScale = 0.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Thermal", meta=(ClampMin="1.0"))
	float MaxHeat = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Thermal", meta=(ClampMin="0.0"))
	float JetpackHeatPerSecond = 26.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Thermal", meta=(ClampMin="0.0"))
	float MoveHeatPerSecond = 4.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Thermal", meta=(ClampMin="0.0"))
	float CoolingPerSecond = 14.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Thermal", meta=(ClampMin="0.1", ClampMax="0.95"))
	float OverheatReleaseThreshold = 0.65f;

	UFUNCTION(BlueprintPure, Category="Power") float GetEnergy() const { return Energy; }
	UFUNCTION(BlueprintPure, Category="Power") float GetMaxEnergy() const { return MaxEnergy; }
	UFUNCTION(BlueprintPure, Category="Power") float GetEnergyPercent() const { return MaxEnergy > 0.f ? FMath::Clamp(Energy / MaxEnergy, 0.f, 1.f) : 0.f; }
	UFUNCTION(BlueprintPure, Category="Power") ENGRobotPowerState GetPowerState() const { return PowerState; }
	UFUNCTION(BlueprintPure, Category="Power") bool IsDepleted() const { return PowerState == ENGRobotPowerState::Depleted; }
	UFUNCTION(BlueprintPure, Category="Power") bool IsCharging() const { return bCharging; }
	UFUNCTION(BlueprintPure, Category="Power") bool HasInstalledBattery() const { return InstalledBatteryClass != nullptr; }
	UFUNCTION(BlueprintPure, Category="Power") TSubclassOf<UNGInventoryItemDefinition> GetInstalledBatteryClass() const { return InstalledBatteryClass; }

	UFUNCTION(BlueprintPure, Category="Thermal") float GetHeat() const { return Heat; }
	UFUNCTION(BlueprintPure, Category="Thermal") float GetMaxHeat() const { return MaxHeat; }
	UFUNCTION(BlueprintPure, Category="Thermal") float GetHeatPercent() const { return MaxHeat > 0.f ? FMath::Clamp(Heat / MaxHeat, 0.f, 1.f) : 0.f; }
	UFUNCTION(BlueprintPure, Category="Thermal") bool IsOverheated() const { return bOverheated; }

	UFUNCTION(BlueprintCallable, Category="Power") void AddEnergy(float Amount);
	UFUNCTION(BlueprintCallable, Category="Power") void ConsumeEnergy(float Amount);
	UFUNCTION(BlueprintCallable, Category="Power") void SetEnergyForTest(float NewEnergy);
	UFUNCTION(BlueprintCallable, Category="Thermal") void AddHeat(float Amount);
	bool SwapInstalledBattery(TSubclassOf<UNGInventoryItemDefinition> NewBatteryClass, float NewCharge, float NewMaxCharge, FNGItemState& OutPreviousBattery);
	void NotifyExternalCharge(float DeltaEnergy);

	UPROPERTY(BlueprintAssignable, Category="Power") FNGEnergyChanged OnEnergyChanged;
	UPROPERTY(BlueprintAssignable, Category="Thermal") FNGHeatChanged OnHeatChanged;
	UPROPERTY(BlueprintAssignable, Category="Power") FNGPowerStateChanged OnPowerStateChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	ENGRobotPowerState ComputePowerState() const;
	void SetEnergyInternal(float NewEnergy);
	void SetHeatInternal(float NewHeat);
	void RefreshPowerState();

	UFUNCTION() void OnRep_Energy();
	UFUNCTION() void OnRep_Heat();
	UFUNCTION() void OnRep_PowerState(ENGRobotPowerState OldState);

	UPROPERTY(ReplicatedUsing=OnRep_Energy)
	float Energy = 100.f;

	UPROPERTY(ReplicatedUsing=OnRep_Heat)
	float Heat = 0.f;

	UPROPERTY(Replicated)
	bool bOverheated = false;

	UPROPERTY(ReplicatedUsing=OnRep_PowerState)
	ENGRobotPowerState PowerState = ENGRobotPowerState::Nominal;

	UPROPERTY(Replicated)
	bool bCharging = false;

	UPROPERTY(EditDefaultsOnly, Replicated, Category="Power")
	TSubclassOf<UNGInventoryItemDefinition> InstalledBatteryClass;

	double LastExternalChargeTime = -10.0;
};

UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent))
class NEXTGENONE_API UNGInductionChargerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power", meta=(ClampMin="50.0", Units="cm"))
	float ChargeRadius = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power", meta=(ClampMin="0.1"))
	float ChargeRatePerSecond = 18.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FTimerHandle ChargeTimer;
	void PulseCharge();
};
