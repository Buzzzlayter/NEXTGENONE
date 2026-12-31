#include "Map/UIMapCapture.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/App.h"

AUIMapCapture::AUIMapCapture()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Map Camera"));
	Capture->SetupAttachment(GetRootComponent());
	Capture->SetRelativeLocationAndRotation(FVector(0.0, 0.0, 10000.0), FRotator(-90.0, 0.0, 0.0));
	Capture->ProjectionType = ECameraProjectionMode::Orthographic;
	Capture->OrthoWidth = MapBoundsWidth;
	Capture->bAutoCalculateOrthoPlanes = true;
	Capture->bUpdateOrthoPlanes = false;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ShowFlags.SetTemporalAA(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->ShowFlags.SetDepthOfField(false);
	Capture->ShowFlags.SetEyeAdaptation(false);
	Capture->ShowFlags.SetBloom(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
}

void AUIMapCapture::SetMapBounds(float NewOrthoWidth)
{
	MapBoundsWidth = FMath::Clamp(NewOrthoWidth, 500.f, 500000.f);
	if (Capture)
	{
		Capture->OrthoWidth = MapBoundsWidth;
	}
	bHasCapturedOnce = false;
}

void AUIMapCapture::ExpandMapBounds(float DeltaOrthoWidth)
{
	SetMapBounds(MapBoundsWidth + DeltaOrthoWidth);
}

float AUIMapCapture::GetMapBounds() const
{
	return Capture ? Capture->OrthoWidth : MapBoundsWidth;
}

FVector2D AUIMapCapture::WorldToMapUV(const FVector& Position) const
{
	const FVector Offset = Position - Capture->GetComponentLocation();
	const double Width = Capture->OrthoWidth;
	if (Width <= KINDA_SMALL_NUMBER) return FVector2D(0.5, 0.5);
	return FVector2D(0.5 + (Offset | Capture->GetRightVector()) / Width,
		0.5 - (Offset | Capture->GetUpVector()) / Width);
}

FVector AUIMapCapture::MapUVToWorld(const FVector2D& MapUV) const
{
	const double Width = Capture->OrthoWidth;
	const FVector RayOrigin = Capture->GetComponentLocation()
		+ Capture->GetRightVector() * ((MapUV.X - 0.5) * Width)
		+ Capture->GetUpVector() * ((0.5 - MapUV.Y) * Width);

	if (const UWorld* World = GetWorld())
	{
		FHitResult Hit;
		const float TraceDistance = FMath::Max(CaptureDistance * 3.f, 50000.f);
		const FVector RayEnd = RayOrigin + Capture->GetForwardVector() * TraceDistance;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(UIMapUVTrace), false);
		if (World->LineTraceSingleByChannel(Hit, RayOrigin, RayEnd, ECC_Visibility, Params))
		{
			return Hit.ImpactPoint;
		}
	}

	if (bFollowLocalPlayer && bHasCapturedOnce)
	{
		const FVector Forward = Capture->GetForwardVector();
		const double Depth = (LastCaptureFocus - RayOrigin) | Forward;
		return RayOrigin + Forward * Depth;
	}
	return RayOrigin;
}

void AUIMapCapture::CaptureNow()
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender()) return;
	if (!Capture || Capture->ProjectionType != ECameraProjectionMode::Orthographic || Capture->OrthoWidth <= 0.f
		|| Capture->bUseCustomProjectionMatrix)
	{
		UE_LOG(LogTemp, Warning, TEXT("Map capture %s requires an orthographic camera."), *GetName());
		return;
	}

	const int32 Resolution = FMath::Clamp(MapResolution, 128, 4096);
	if (!MapRenderTarget)
	{
		MapRenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, Resolution, Resolution, RTF_RGBA8_SRGB);
		if (!MapRenderTarget) return;
		MapRenderTarget->SetFlags(RF_Transient);
	}

	TGuardValue<TObjectPtr<UTextureRenderTarget2D>> CaptureTarget(Capture->TextureTarget, MapRenderTarget);
	Capture->CaptureScene();
	bHasCapturedOnce = true;
	++CaptureSerial;
}

UTextureRenderTarget2D* AUIMapCapture::GetOrCaptureMap()
{
	if (!bHasCapturedOnce || !MapRenderTarget)
	{
		if (Capture) Capture->OrthoWidth = MapBoundsWidth;
		CaptureNow();
	}
	return MapRenderTarget.Get();
}

bool AUIMapCapture::UpdateForPawn(const APawn* Pawn, bool bForceRecapture)
{
	if (!bFollowLocalPlayer || !Pawn || !Capture) return false;

	const FVector Focus = Pawn->GetActorLocation();
	const FVector Up = Pawn->GetActorUpVector().GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);

	const bool bBoundsChanged = !FMath::IsNearlyEqual(LastCapturedBoundsWidth, MapBoundsWidth, 1.f);
	const bool bMovedFar = !bHasCapturedOnce || FVector::DistSquared(Focus, LastCaptureFocus) >= FMath::Square(RecaptureMoveThreshold);
	const bool bTilted = !bHasCapturedOnce || (Up | LastCaptureUp) < RecaptureUpDotThreshold;

	if (!bForceRecapture && !bBoundsChanged && !bMovedFar && !bTilted)
	{
		return false;
	}

	// Keep North stable across frames on a 3D spherical asteroid using parallel transport of ReferenceNorth.
	FVector North = ReferenceNorth - Up * (ReferenceNorth | Up);
	if (!North.Normalize())
	{
		North = FVector::VectorPlaneProject(FVector::UpVector, Up);
		if (!North.Normalize())
		{
			North = FVector::VectorPlaneProject(Pawn->GetActorForwardVector(), Up);
			if (!North.Normalize())
			{
				North = FVector::ForwardVector;
			}
		}
	}
	ReferenceNorth = North;

	const FVector CameraLocation = Focus + Up * CaptureDistance;
	const FRotator CameraRotation = FRotationMatrix::MakeFromXZ(-Up, North).Rotator();

	Capture->OrthoWidth = MapBoundsWidth;
	Capture->SetWorldLocationAndRotation(CameraLocation, CameraRotation);
	Capture->UpdateComponentToWorld();

	LastCaptureFocus = Focus;
	LastCaptureUp = Up;
	LastCapturedBoundsWidth = MapBoundsWidth;

	CaptureNow();
	return true;
}
