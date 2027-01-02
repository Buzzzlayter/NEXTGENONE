#include "Gameplay/Player/NextgenonePlayerController.h"
#include "Gameplay/UI/NGFpsOverlayWidget.h"
#include "Gameplay/UI/NGPowerOverlayWidget.h"
#include "Map/UIMarkerSubsystem.h"
#include "Character/ALSBaseCharacter.h"
#include "Character/ALSCharacterMovementComponent.h"
#include "NGGameUserSettings.h"
#include "Input/NGGameplayInputComponent.h"
#include "Components/ALSDebugComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	template <typename TWidget>
	TSubclassOf<TWidget> ResolveOverlayWidgetClass(TSubclassOf<TWidget> ConfiguredClass, const TCHAR* IniKey)
	{
		if (ConfiguredClass) return ConfiguredClass;
		FString AssetPath;
		if (GConfig && GConfig->GetString(TEXT("UI"), IniKey, AssetPath, GGameIni) && !AssetPath.IsEmpty())
		{
			if (UClass* Loaded = LoadClass<TWidget>(nullptr, *AssetPath))
			{
				return Loaded;
			}
		}
		return TWidget::StaticClass();
	}
}

void ANextgenonePlayerController::UpdateRotation(float DeltaTime)
{
	ACharacter* ControlledCharacter = GetCharacter();
	const FVector Up = ControlledCharacter ? -ControlledCharacter->GetCharacterMovement()->GetGravityDirection() : FVector::UpVector;
	const auto* Movement = ControlledCharacter ? Cast<UALSCharacterMovementComponent>(ControlledCharacter->GetCharacterMovement()) : nullptr;
	if (!PlayerCameraManager || (Movement ? !Movement->UsesGravityFrame() : Up.Equals(FVector::UpVector, UE_KINDA_SMALL_NUMBER)))
	{
		PreviousViewUp = FVector::UpVector;
		Super::UpdateRotation(DeltaTime);
		return;
	}

	const FQuat Transport = FQuat::FindBetweenNormals(PreviousViewUp, Up);
	PreviousViewUp = Up;
	const FQuat Frame = FQuat::FindBetweenNormals(FVector::UpVector, Up);
	FRotator LocalView = (Frame.Inverse() * Transport * GetControlRotation().Quaternion()).Rotator();
	LocalView.Roll = 0.0;
	FRotator Delta = RotationInput;
	PlayerCameraManager->ProcessViewRotation(DeltaTime, LocalView, Delta);
	const FRotator View = (Frame * LocalView.Quaternion()).Rotator();
	SetControlRotation(View);
	ControlledCharacter->FaceRotation(View, DeltaTime);
}

void ANextgenonePlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (IsLocalController())
    {
        if (auto* Markers = GetWorld()->GetSubsystem<UUIMarkerSubsystem>())
            Markers->ExtendMap.BindStatic(&ANextgenonePlayerController::ExtendMap);
        if (auto* Settings = UNGGameUserSettings::Get())
        {
            Settings->RunStartupBenchmark();
            Settings->ApplyForPlayer(*this);
        }
        if (GetNetMode() != NM_DedicatedServer && !FpsOverlay)
        {
            const TSubclassOf<UNGFpsOverlayWidget> ResolvedFpsClass = ResolveOverlayWidgetClass(FpsOverlayClass, TEXT("FpsOverlayClass"));
            FpsOverlay = CreateWidget<UNGFpsOverlayWidget>(this, ResolvedFpsClass);
            if (FpsOverlay)
            {
                FpsOverlay->AddToViewport(1000);
            }
        }
        if (GetNetMode() != NM_DedicatedServer && !PowerOverlay)
        {
            const TSubclassOf<UNGPowerOverlayWidget> ResolvedPowerClass = ResolveOverlayWidgetClass(PowerOverlayClass, TEXT("PowerOverlayClass"));
            PowerOverlay = CreateWidget<UNGPowerOverlayWidget>(this, ResolvedPowerClass);
            if (PowerOverlay)
            {
                PowerOverlay->AddToViewport(999);
            }
        }
    }
}

void ANextgenonePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (FpsOverlay)
    {
        FpsOverlay->RemoveFromParent();
        FpsOverlay = nullptr;
    }
    if (PowerOverlay)
    {
        PowerOverlay->RemoveFromParent();
        PowerOverlay = nullptr;
    }
    Super::EndPlay(EndPlayReason);
}
void ANextgenonePlayerController::SetupInputComponent()
{
    // ALS auto-binds by action name and adds its own contexts. The Pawn now owns gameplay bindings.
    APlayerController::SetupInputComponent();
}
void ANextgenonePlayerController::RefreshPawnPresentation()
{
	PreviousViewUp = FVector::UpVector;
	if (APawn* PriorGameplayPawn = PreviousInputPawn.Get(); PriorGameplayPawn && PriorGameplayPawn != GetPawn())
		if (auto* Input = PriorGameplayPawn->FindComponentByClass<UNGGameplayInputComponent>()) Input->ShutdownInput();
	PreviousInputPawn = GetPawn();
    PossessedCharacter = Cast<AALSBaseCharacter>(GetPawn());
    if (GetNetMode() != NM_DedicatedServer) SetupCamera();
    if (PossessedCharacter)
        if (auto* Debug = PossessedCharacter->FindComponentByClass<UALSDebugComponent>()) Debug->OnPlayerControllerInitialized(this);
}
void ANextgenonePlayerController::OnPossess(APawn* ControlledPawn)
{
    APlayerController::OnPossess(ControlledPawn);
    RefreshPawnPresentation();
}
void ANextgenonePlayerController::OnRep_Pawn()
{
    APlayerController::OnRep_Pawn();
    RefreshPawnPresentation();
}
