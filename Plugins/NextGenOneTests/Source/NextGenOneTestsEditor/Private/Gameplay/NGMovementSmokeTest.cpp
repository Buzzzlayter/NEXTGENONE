#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Input/NGCharacterInputComponent.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "GameplayTags/NGGameplayTags.h"
#include "HAL/PlatformTime.h"
#include "Input/NGGameplayInputConfig.h"
#include "Input/PlayerInputSubsystem.h"
#include "InputAction.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"

namespace
{
constexpr TCHAR TestMap[] = TEXT("/Game/Maps/Gameplay");
constexpr double ReadyTimeout = 45.0;
constexpr double MotionTimeout = 10.0;
constexpr double HoldSeconds = 1.0;
constexpr double StopSeconds = 0.25;
constexpr double MinDistanceCm = 50.0;
constexpr double IdleSpeedCmPerSecond = 10.0;

class FNGInputDriver
{
public:
	FNGInputDriver() = default;
	FNGInputDriver(const FNGInputDriver&) = delete;
	FNGInputDriver& operator=(const FNGInputDriver&) = delete;
	~FNGInputDriver() { Stop(); }

	bool Start(UEnhancedInputLocalPlayerSubsystem& Input, UInputAction& Action, const FInputActionValue& Value)
	{
		if (ActiveAction.IsValid() || Input.GetContinuouslyInjectedInputs().Contains(&Action)) return false;
		Subsystem = &Input;
		ActiveAction = &Action;
		Input.StartContinuousInputInjectionForAction(&Action, Value, {}, {});
		return true;
	}

	void Stop()
	{
		if (Subsystem.IsValid() && ActiveAction.IsValid())
			Subsystem->StopContinuousInputInjectionForAction(ActiveAction.Get());
		ActiveAction.Reset();
		Subsystem.Reset();
	}

private:
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> Subsystem;
	TWeakObjectPtr<UInputAction> ActiveAction;
};

class FNGMoveAndStopCommand final : public IAutomationLatentCommand
{
public:
	explicit FNGMoveAndStopCommand(FAutomationTestBase& InTest) : Test(InTest) {}
	~FNGMoveAndStopCommand() override { EndOwnedSession(); }

	bool Update() override
	{
		const double Now = FPlatformTime::Seconds();
		if (Phase == EPhase::Start)
		{
			if (!GEditor || GEditor->IsPlayingSessionInEditor() || GEditor->IsPlaySessionRequestQueued())
			{
				Test.AddError(TEXT("Input smoke requires an idle editor; no PIE session was started."));
				return true;
			}
			PlaySettings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage()));
			PlaySettings->SetRunUnderOneProcess(true);
			PlaySettings->SetPlayNetMode(EPlayNetMode::PIE_Standalone);
			PlaySettings->SetPlayNumberOfClients(1);
			PlaySettings->bLaunchSeparateServer = false;

			FRequestPlaySessionParams Params;
			Params.WorldType = EPlaySessionWorldType::PlayInEditor;
			Params.SessionDestination = EPlaySessionDestinationType::InProcess;
			Params.EditorPlaySettings = PlaySettings.Get();
			Params.GlobalMapOverride = TestMap;
			Params.bAllowOnlineSubsystem = false;
			GEditor->RequestPlaySession(Params);
			bOwnSession = true;
			Phase = EPhase::Ready;
			Deadline = Now + ReadyTimeout;
			return false;
		}

		if (Phase == EPhase::Cleanup)
		{
			if (!GEditor || (!GEditor->IsPlayingSessionInEditor() && !GEditor->IsPlaySessionRequestQueued()))
			{
				bOwnSession = false;
				return true;
			}
			if (Now >= Deadline)
			{
				Test.AddError(TEXT("Owned PIE session did not finish before cleanup deadline."));
				return true;
			}
			return false;
		}

		FString WaitingFor;
		UWorld* PlayWorld = nullptr;
		APlayerController* LocalPC = nullptr;
		ANextgenoneCharacter* Character = nullptr;
		UEnhancedInputLocalPlayerSubsystem* Enhanced = nullptr;
		UInputAction* Move = nullptr;
		if (!ResolvePlayer(PlayWorld, LocalPC, Character, Enhanced, Move, WaitingFor))
		{
			if (Phase != EPhase::Ready || Now >= Deadline)
				return Fail(FString::Printf(TEXT("Gameplay not ready: %s"), *WaitingFor));
			return false;
		}

		const double WorldSeconds = PlayWorld->GetTimeSeconds();
		const double Speed = Character->GetVelocity().Size();
		auto* PlayerInput = Enhanced->GetPlayerInput();
		const double ActionMagnitude = PlayerInput->GetActionValue(Move).GetMagnitude();

		if (Phase == EPhase::Ready)
		{
			if (Speed > IdleSpeedCmPerSecond || ActionMagnitude > 0.01)
			{
				if (Now >= Deadline) return Fail(TEXT("Character or movement action is not idle at the starting point."));
				return false;
			}
			World = PlayWorld;
			Controller = LocalPC;
			Pawn = Character;
			MoveAction = Move;
			StartPosition = Character->GetActorLocation();
			StartWorldSeconds = WorldSeconds;
			if (!Driver.Start(*Enhanced, *Move, FInputActionValue(FVector2D(0.0, 1.0))))
				return Fail(TEXT("Movement action already has a continuous injection."));
			Test.AddInfo(FString::Printf(TEXT("Start: %s; action: %s; position: %s"), *PlayWorld->GetMapName(), *Move->GetPathName(), *StartPosition.ToString()));
			Deadline = Now + MotionTimeout;
			Phase = EPhase::Move;
			return false;
		}

		if (World.Get() != PlayWorld || Controller.Get() != LocalPC || Pawn.Get() != Character || MoveAction.Get() != Move)
			return Fail(TEXT("Play world, local controller, Pawn or action changed during the scenario."));
		if (Now >= Deadline)
			return Fail(FString::Printf(TEXT("Movement/stop deadline: phase=%d, speed=%.2f cm/s, action=%.3f"), static_cast<int32>(Phase), Speed, ActionMagnitude));

		if (Phase == EPhase::Move)
		{
			bSawAction = bSawAction || ActionMagnitude > 0.1;
			if (WorldSeconds - StartWorldSeconds < HoldSeconds) return false;

			const double Distance = FVector::Dist2D(StartPosition, Character->GetActorLocation());
			Driver.Stop();
			Test.AddInfo(FString::Printf(TEXT("Held %.2f game seconds; horizontal displacement %.2f cm."), WorldSeconds - StartWorldSeconds, Distance));
			if (!bSawAction || Distance <= MinDistanceCm)
				return Fail(FString::Printf(TEXT("Expected active movement action and displacement > %.1f cm, action=%d, actual=%.2f cm."), MinDistanceCm, bSawAction, Distance));
			ReleaseWorldSeconds = WorldSeconds;
			Deadline = Now + MotionTimeout;
			Phase = EPhase::Stop;
			return false;
		}

		if (Enhanced->GetContinuouslyInjectedInputs().Contains(Move))
			return Fail(TEXT("Continuous movement injection was not removed."));
		if (Speed <= IdleSpeedCmPerSecond && ActionMagnitude <= 0.01)
		{
			if (!IdleSince.IsSet()) IdleSince = WorldSeconds;
			if (WorldSeconds - IdleSince.GetValue() >= StopSeconds)
			{
				Test.AddInfo(FString::Printf(TEXT("Stopped in %.2f game seconds; velocity %.2f cm/s; action %.3f."), WorldSeconds - ReleaseWorldSeconds, Speed, ActionMagnitude));
				return Finish();
			}
		}
		else IdleSince.Reset();
		return false;
	}

private:
	enum class EPhase { Start, Ready, Move, Stop, Cleanup };

	static bool ResolvePlayer(UWorld*& OutWorld, APlayerController*& OutController, ANextgenoneCharacter*& OutPawn,
		UEnhancedInputLocalPlayerSubsystem*& OutInput, UInputAction*& OutAction, FString& WaitingFor)
	{
		WaitingFor = TEXT("one standalone PIE world on /Game/Maps/Gameplay");
		if (!GEngine) return false;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType != EWorldType::PIE || !Context.World()) continue;
			if (OutWorld) return false;
			OutWorld = Context.World();
		}
		if (!OutWorld || OutWorld->GetNetMode() != NM_Standalone || !OutWorld->HasBegunPlay()
			|| UWorld::RemovePIEPrefix(OutWorld->GetOutermost()->GetName(), nullptr) != TestMap) return false;

		WaitingFor = TEXT("one local player and its possessed NEXTGENONE character");
		UGameInstance* Game = OutWorld->GetGameInstance();
		if (!Game || Game->GetLocalPlayers().Num() != 1) return false;
		ULocalPlayer* Local = Game->GetLocalPlayers()[0];
		OutController = Local ? Local->GetPlayerController(OutWorld) : nullptr;
		if (!OutController || !OutController->IsLocalController() || OutController->GetLocalPlayer() != Local
			|| OutController->GetWorld() != OutWorld || OutController->IsMoveInputIgnored()) return false;
		OutPawn = Cast<ANextgenoneCharacter>(OutController->GetPawn());
		if (!OutPawn || !OutPawn->IsLocallyControlled() || OutPawn->GetController() != OutController || !OutPawn->HasActorBegunPlay()) return false;

		WaitingFor = TEXT("Alive gameplay resources, owned ASC, health and grounded movement");
		const auto* Machine = OutPawn->CharacterStateMachine.Get();
		const auto* ASC = Machine ? Machine->GetReadyASC() : nullptr;
		const auto* PlayerState = OutController->GetPlayerState<APlayerState>();
		if (!PlayerState || OutPawn->GetPlayerState() != PlayerState || !Machine || !Machine->IsGameplayReady(TAG_NGAlive) || !ASC || ASC->GetOwnerActor() != PlayerState
			|| ASC->GetAvatarActor() != OutPawn || OutPawn->IsDead() || OutPawn->GetHealth() <= 0.f
			|| !OutPawn->GetCharacterMovement() || !OutPawn->GetCharacterMovement()->IsMovingOnGround()) return false;

		WaitingFor = TEXT("unblocked Enhanced Input and actual Axis2D Input.Move action in active mappings");
		const auto* Policy = Local->GetSubsystem<UPlayerInputSubsystem>();
		OutInput = Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
		const auto* Adapter = OutPawn->GameplayInput.Get();
		const auto* Config = Adapter ? Adapter->InputConfig.Get() : nullptr;
		OutAction = Config ? Config->FindNativeInputAction(TAG_InputMove) : nullptr;
		return Policy && !Policy->IsGameplayInputBlocked() && OutInput && OutInput->GetPlayerInput()
			&& OutAction && OutAction->ValueType == EInputActionValueType::Axis2D
			&& !OutInput->QueryKeysMappedToAction(OutAction).IsEmpty();
	}

	bool Fail(const FString& Reason)
	{
		Test.AddError(Reason);
		return Finish();
	}

	bool Finish()
	{
		EndOwnedSession();
		Phase = EPhase::Cleanup;
		Deadline = FPlatformTime::Seconds() + MotionTimeout;
		return false;
	}

	void EndOwnedSession()
	{
		Driver.Stop();
		if (!bOwnSession || !GEditor) return;
		if (GEditor->IsPlaySessionRequestQueued()) GEditor->CancelRequestPlaySession();
		if (GEditor->IsPlayingSessionInEditor()) GEditor->RequestEndPlayMap();
	}

	FAutomationTestBase& Test;
	FNGInputDriver Driver;
	TStrongObjectPtr<ULevelEditorPlaySettings> PlaySettings;
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<APlayerController> Controller;
	TWeakObjectPtr<ANextgenoneCharacter> Pawn;
	TWeakObjectPtr<UInputAction> MoveAction;
	FVector StartPosition = FVector::ZeroVector;
	TOptional<double> IdleSince;
	EPhase Phase = EPhase::Start;
	double Deadline = 0.0;
	double StartWorldSeconds = 0.0;
	double ReleaseWorldSeconds = 0.0;
	bool bOwnSession = false;
	bool bSawAction = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGMovementSmokeTest, "NextGenOne.Playtest.Movement.MoveAndStop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGMovementSmokeTest::RunTest(const FString& Parameters)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("unattended")))
	{
		AddError(TEXT("Run this scenario in the isolated unattended Run-NGAutomation.ps1 process."));
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FNGMoveAndStopCommand>(*this));
	return true;
}

#endif
