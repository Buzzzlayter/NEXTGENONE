#include "Gameplay/Character/NGRobotPowerComponent.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Gameplay/Character/NGCharacterMovementComponent.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "GameplayTags/NGGameplayTags.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs CmdSetRobotPower(
		TEXT("ng.Power.Set"),
		TEXT("Set player robot battery energy (0..100) for testing, e.g. ng.Power.Set 15"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.IsEmpty()) return;
			const float Value = FCString::Atof(*Args[0]);
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				if (APawn* Pawn = It->IsValid() ? It->Get()->GetPawn() : nullptr)
				{
					if (UNGRobotPowerComponent* Power = Pawn->FindComponentByClass<UNGRobotPowerComponent>())
					{
						Power->SetEnergyForTest(Value);
					}
				}
			}
		}));
}

UNGRobotPowerComponent::UNGRobotPowerComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.2f;
}

void UNGRobotPowerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UNGRobotPowerComponent, Energy);
	DOREPLIFETIME(UNGRobotPowerComponent, Heat);
	DOREPLIFETIME(UNGRobotPowerComponent, bOverheated);
	DOREPLIFETIME(UNGRobotPowerComponent, PowerState);
	DOREPLIFETIME(UNGRobotPowerComponent, bCharging);
	DOREPLIFETIME(UNGRobotPowerComponent, InstalledBatteryClass);
}

void UNGRobotPowerComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Energy = FMath::Clamp(Energy, 0.f, FMath::Max(1.f, MaxEnergy));
		PowerState = ComputePowerState();
	}
	else
	{
		SetComponentTickEnabled(false);
	}
}

void UNGRobotPowerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || DeltaTime <= 0.f) return;

	if (const ANextgenoneCharacter* NGChar = Cast<ANextgenoneCharacter>(Owner); NGChar && NGChar->IsDead())
	{
		bCharging = false;
		return;
	}

	const UWorld* World = GetWorld();
	const bool bRecentlyCharged = World && (World->GetTimeSeconds() - LastExternalChargeTime) <= 1.1;
	bCharging = bRecentlyCharged && Energy < MaxEnergy - KINDA_SMALL_NUMBER;

	float DrainRate = IdleDrainPerSecond;
	float HeatDeltaRate = -CoolingPerSecond;
	if (const ACharacter* Char = Cast<ACharacter>(Owner))
	{
		if (const UNGCharacterMovementComponent* Move = Cast<UNGCharacterMovementComponent>(Char->GetCharacterMovement()))
		{
			if (Move->IsJetpackThrustActive())
			{
				DrainRate += JetpackDrainPerSecond;
				HeatDeltaRate = JetpackHeatPerSecond;
			}
			else if (Move->Velocity.SizeSquared() > 400.0)
			{
				DrainRate += MoveDrainPerSecond;
				HeatDeltaRate = MoveHeatPerSecond - CoolingPerSecond;
			}
		}
	}

	if (!bRecentlyCharged && DrainRate > 0.f && Energy > 0.f)
	{
		SetEnergyInternal(Energy - DrainRate * DeltaTime);
	}
	if (!FMath::IsNearlyZero(HeatDeltaRate))
	{
		SetHeatInternal(Heat + HeatDeltaRate * DeltaTime);
	}
}

void UNGRobotPowerComponent::AddEnergy(float Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Amount <= 0.f) return;
	SetEnergyInternal(Energy + Amount);
}

void UNGRobotPowerComponent::ConsumeEnergy(float Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Amount <= 0.f) return;
	SetEnergyInternal(Energy - Amount);
}

void UNGRobotPowerComponent::SetEnergyForTest(float NewEnergy)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	SetEnergyInternal(NewEnergy);
}

void UNGRobotPowerComponent::AddHeat(float Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || FMath::IsNearlyZero(Amount)) return;
	SetHeatInternal(Heat + Amount);
}

bool UNGRobotPowerComponent::SwapInstalledBattery(TSubclassOf<UNGInventoryItemDefinition> NewBatteryClass,
	float NewCharge, float NewMaxCharge, FNGItemState& OutPreviousBattery)
{
	OutPreviousBattery = {};
	if (!GetOwner() || !GetOwner()->HasAuthority() || !NewBatteryClass) return false;

	const bool bHadPrevious = InstalledBatteryClass != nullptr;
	if (bHadPrevious)
	{
		OutPreviousBattery.ItemClass = InstalledBatteryClass;
		OutPreviousBattery.Count = 1;
		OutPreviousBattery.StatStacks.Add(TAG_NGBatteryCharge, FMath::Max(0, FMath::RoundToInt(Energy)));
	}

	InstalledBatteryClass = NewBatteryClass;
	MaxEnergy = FMath::Max(1.f, NewMaxCharge);
	SetEnergyInternal(FMath::Clamp(NewCharge, 0.f, MaxEnergy));
	return bHadPrevious;
}

void UNGRobotPowerComponent::NotifyExternalCharge(float DeltaEnergy)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || DeltaEnergy <= 0.f) return;
	if (const UWorld* World = GetWorld())
	{
		LastExternalChargeTime = World->GetTimeSeconds();
	}
	bCharging = Energy < MaxEnergy - KINDA_SMALL_NUMBER;
	SetEnergyInternal(Energy + DeltaEnergy);
}

ENGRobotPowerState UNGRobotPowerComponent::ComputePowerState() const
{
	const float Pct = GetEnergyPercent();
	if (Pct <= UE_KINDA_SMALL_NUMBER) return ENGRobotPowerState::Depleted;
	if (Pct <= CriticalPowerThreshold) return ENGRobotPowerState::Critical;
	if (Pct <= LowPowerThreshold) return ENGRobotPowerState::Low;
	return ENGRobotPowerState::Nominal;
}

void UNGRobotPowerComponent::SetEnergyInternal(float NewEnergy)
{
	const float Clamped = FMath::Clamp(NewEnergy, 0.f, FMath::Max(1.f, MaxEnergy));
	if (FMath::IsNearlyEqual(Energy, Clamped, 0.001f)) return;
	Energy = Clamped;
	OnEnergyChanged.Broadcast(Energy, MaxEnergy);
	RefreshPowerState();
}

void UNGRobotPowerComponent::SetHeatInternal(float NewHeat)
{
	const float SafeMax = FMath::Max(1.f, MaxHeat);
	const float Clamped = FMath::Clamp(NewHeat, 0.f, SafeMax);
	if (FMath::IsNearlyEqual(Heat, Clamped, 0.001f)) return;
	Heat = Clamped;
	const float Pct = Heat / SafeMax;
	if (Pct >= 1.f - UE_KINDA_SMALL_NUMBER)
	{
		bOverheated = true;
	}
	else if (bOverheated && Pct <= OverheatReleaseThreshold)
	{
		bOverheated = false;
	}
	OnHeatChanged.Broadcast(Heat, MaxHeat);
}

void UNGRobotPowerComponent::RefreshPowerState()
{
	const ENGRobotPowerState Next = ComputePowerState();
	if (Next == PowerState) return;
	const ENGRobotPowerState Prev = PowerState;
	PowerState = Next;
	OnPowerStateChanged.Broadcast(Prev, PowerState);
}

void UNGRobotPowerComponent::OnRep_Energy()
{
	OnEnergyChanged.Broadcast(Energy, MaxEnergy);
}

void UNGRobotPowerComponent::OnRep_Heat()
{
	OnHeatChanged.Broadcast(Heat, MaxHeat);
}

void UNGRobotPowerComponent::OnRep_PowerState(ENGRobotPowerState OldState)
{
	if (OldState != PowerState)
	{
		OnPowerStateChanged.Broadcast(OldState, PowerState);
	}
}

void UNGInductionChargerComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority() && ChargeRadius > 0.f && ChargeRatePerSecond > 0.f)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(ChargeTimer, this, &UNGInductionChargerComponent::PulseCharge, 0.5f, true);
		}
	}
}

void UNGInductionChargerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChargeTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UNGInductionChargerComponent::PulseCharge()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !Owner->HasAuthority() || !World || ChargeRadius <= 0.f || ChargeRatePerSecond <= 0.f) return;

	const FVector Origin = Owner->GetActorLocation();
	const double RadiusSq = FMath::Square(static_cast<double>(ChargeRadius));
	const float Step = ChargeRatePerSecond * 0.5f;
	for (TActorIterator<ANextgenoneCharacter> It(World); It; ++It)
	{
		ANextgenoneCharacter* Char = *It;
		if (!IsValid(Char) || Char->IsDead()) continue;
		if (FVector::DistSquared(Origin, Char->GetActorLocation()) > RadiusSq) continue;
		if (UNGRobotPowerComponent* Power = Char->RobotPower)
		{
			Power->NotifyExternalCharge(Step);
		}
	}
}
