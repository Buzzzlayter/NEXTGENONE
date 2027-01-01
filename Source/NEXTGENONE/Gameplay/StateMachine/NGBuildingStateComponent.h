#pragma once

#include "CoreMinimal.h"
#include "Components/UIWidgetMounterComponent.h"
#include "HFSMStateComponent.h"
#include "Input/UIInputHintWidget.h"
#include "NGBuildingStateComponent.generated.h"

class APawn;
class APlayerController;
class UNGBuildBlockPickerWidget;
class UNGBuildComponent;
class UNGCharacterInputComponent;

/**
 * Place on FSMState_GameRoot. Routes the UI HFSM into and out of FSMState_GameBuilding
 * whenever the local player's UNGBuildComponent enters or exits construction mode.
 */
UCLASS(Blueprintable, EditInlineNew, meta=(DisplayName="Building UI Router"))
class NEXTGENONE_API UNGBuildingRouterStateComponent : public UHFSMStateComponent
{
	GENERATED_BODY()

public:
	UNGBuildingRouterStateComponent();

	/** Event queued on the owning FSM (FSMState_GameRoot) when construction mode becomes active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Building")
	FName EnterEvent = TEXT("Building");

	/** Event queued on the owning FSM when construction mode ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Building")
	FName ExitEvent = TEXT("Back");

	virtual void Enter() override;
	virtual void Tick(float DeltaTime) override;
	virtual void Exit(FName Event) override;

#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category="Building|Editor")
	static bool WireBuildingStateIntoGameRoot();
#endif

private:
	void BindPawn(APawn* NewPawn);
	UFUNCTION() void PawnChanged(APawn* OldPawn, APawn* NewPawn);
	UFUNCTION() void Route();
	bool ShouldBeInBuildingState() const;

	TWeakObjectPtr<APlayerController> ObservedController;
	TWeakObjectPtr<UNGBuildComponent> ObservedBuilding;
	bool bActive = false;
	bool bBuildingActive = false;
};

/**
 * Place on FSMState_GameBuilding. Ensures construction mode is cleanly closed if the UI state
 * exits externally (e.g. Back / Escape).
 */
UCLASS(Blueprintable, EditInlineNew, meta=(DisplayName="Building Session"))
class NEXTGENONE_API UNGBuildingSessionStateComponent : public UHFSMStateComponent
{
	GENERATED_BODY()

public:
	virtual void Enter() override;
	virtual void Exit(FName Event) override;

private:
	TWeakObjectPtr<UNGBuildComponent> SessionBuilding;
};

/**
 * Place on FSMState_GameBuilding. Listens for the Catalog/Block Picker input (RMB) and mounts/demounts
 * the Block Picker Widget Blueprint into the configured Layout Placeholder via UUIWidgetMounterComponent.
 */
UCLASS(Blueprintable, EditInlineNew, meta=(DisplayName="Build Block Picker Mounter"))
class NEXTGENONE_API UNGBuildBlockPickerStateComponent : public UUIWidgetMounterComponent
{
	GENERATED_BODY()

public:
	UNGBuildBlockPickerStateComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TSubclassOf<UUIKeyHintWidget> HintWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hints")
	TArray<FUIInputHintEntry> PickerHints;

	virtual void Enter() override;
	virtual void Exit(FName Event) override;

private:
	void TogglePicker();
	void ClosePicker();
	UFUNCTION() void HandleBuildStateChanged();

	TWeakObjectPtr<UNGBuildComponent> Building;
	TWeakObjectPtr<UNGCharacterInputComponent> CharacterInput;
};
