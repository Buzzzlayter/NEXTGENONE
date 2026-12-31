#include "Map/UIMapCapture.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/App.h"

namespace
{
	constexpr uint64 SwapFrameDelay = 2;
}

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

void AUIMapCapture::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	State = {};
	bHasCapturedOnce = false;
	MapRenderTarget = nullptr;
	BackBuffer = nullptr;
	Super::EndPlay(EndPlayReason);
}

float AUIMapCapture::GetEffectiveCaptureDistance() const
{
	return FMath::Max(CaptureDistance, MapBoundsWidth * 0.75f);
}

void AUIMapCapture::SetMapBounds(float NewOrthoWidth)
{
	const float Clamped = FMath::Clamp(NewOrthoWidth, MinMapBoundsWidth, FMath::Max(MinMapBoundsWidth, MaxMapBoundsWidth));
	if (FMath::IsNearlyEqual(MapBoundsWidth, Clamped, 0.5f)) return;
	MapBoundsWidth = Clamped;
	if (Capture)
	{
		Capture->OrthoWidth = MapBoundsWidth;
	}
}

void AUIMapCapture::ExpandMapBounds(float DeltaOrthoWidth)
{
	SetMapBounds(MapBoundsWidth + DeltaOrthoWidth);
}

float AUIMapCapture::GetMapBounds() const
{
	if (State.DisplayedProj.bValid)
	{
		return State.DisplayedProj.OrthoWidth;
	}
	return Capture ? Capture->OrthoWidth : MapBoundsWidth;
}

FVector AUIMapCapture::GetCameraRightVector() const
{
	if (State.DisplayedProj.bValid)
	{
		return State.DisplayedProj.CamRight;
	}
	return Capture ? Capture->GetRightVector() : FVector::RightVector;
}

FVector AUIMapCapture::GetCameraUpVector() const
{
	if (State.DisplayedProj.bValid)
	{
		return State.DisplayedProj.CamUp;
	}
	return Capture ? Capture->GetUpVector() : FVector::ForwardVector;
}

FVector2D AUIMapCapture::WorldToMapUV(const FVector& Position) const
{
	if (State.DisplayedProj.bValid)
	{
		const FCapturedProjection& Proj = State.DisplayedProj;
		const double Width = Proj.OrthoWidth;
		if (Width <= KINDA_SMALL_NUMBER) return FVector2D(0.5, 0.5);
		const FVector Offset = Position - Proj.CamLocation;
		return FVector2D(0.5 + (Offset | Proj.CamRight) / Width,
			0.5 - (Offset | Proj.CamUp) / Width);
	}
	if (!Capture) return FVector2D(0.5, 0.5);
	const FVector Offset = Position - Capture->GetComponentLocation();
	const double Width = Capture->OrthoWidth;
	if (Width <= KINDA_SMALL_NUMBER) return FVector2D(0.5, 0.5);
	return FVector2D(0.5 + (Offset | Capture->GetRightVector()) / Width,
		0.5 - (Offset | Capture->GetUpVector()) / Width);
}

FVector AUIMapCapture::MapUVToWorld(const FVector2D& MapUV) const
{
	FVector CamLoc = FVector::ZeroVector;
	FVector CamRight = FVector::RightVector;
	FVector CamUp = FVector::ForwardVector;
	FVector CamForward = FVector::DownVector;
	FVector Focus = LastCaptureFocus;
	double Width = 0.0;

	if (State.DisplayedProj.bValid)
	{
		const FCapturedProjection& Proj = State.DisplayedProj;
		CamLoc = Proj.CamLocation;
		CamRight = Proj.CamRight;
		CamUp = Proj.CamUp;
		CamForward = Proj.CamForward;
		Focus = Proj.Focus;
		Width = Proj.OrthoWidth;
	}
	else if (Capture)
	{
		CamLoc = Capture->GetComponentLocation();
		CamRight = Capture->GetRightVector();
		CamUp = Capture->GetUpVector();
		CamForward = Capture->GetForwardVector();
		Width = Capture->OrthoWidth;
	}
	else
	{
		return FVector::ZeroVector;
	}

	const FVector RayOrigin = CamLoc
		+ CamRight * ((MapUV.X - 0.5) * Width)
		+ CamUp * ((0.5 - MapUV.Y) * Width);

	if (const UWorld* World = GetWorld())
	{
		FHitResult Hit;
		const float TraceDistance = FMath::Max(GetEffectiveCaptureDistance() * 3.f, 100000.f);
		const FVector RayEnd = RayOrigin + CamForward * TraceDistance;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(UIMapUVTrace), false);
		if (World->LineTraceSingleByChannel(Hit, RayOrigin, RayEnd, ECC_Visibility, Params))
		{
			return Hit.ImpactPoint;
		}
	}

	if (bFollowLocalPlayer && bHasCapturedOnce)
	{
		const double Depth = (Focus - RayOrigin) | CamForward;
		return RayOrigin + CamForward * Depth;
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
	const bool bFirstCapture = !bHasCapturedOnce || !State.DisplayedProj.bValid;
	auto& Buffer = bFirstCapture ? MapRenderTarget : BackBuffer;
	if (!IsValid(Buffer.Get()) || Buffer->SizeX != Resolution)
	{
		Buffer = UKismetRenderingLibrary::CreateRenderTarget2D(this, Resolution, Resolution, RTF_RGBA8_SRGB);
		if (Buffer) Buffer->SetFlags(RF_Transient);
	}
	UTextureRenderTarget2D* DestTarget = Buffer.Get();
	if (!DestTarget) return;

	TGuardValue<TObjectPtr<UTextureRenderTarget2D>> CaptureTarget(Capture->TextureTarget, DestTarget);
	const float FarPlane = FMath::Max(static_cast<float>(UE_FLOAT_HUGE_DISTANCE / 4.0), GetEffectiveCaptureDistance() * 2.5f);
	TGuardValue<float> CaptureDepth(Capture->MaxViewDistanceOverride, FMath::Max(Capture->MaxViewDistanceOverride, FarPlane));
	TGuardValue<FEngineShowFlags> CaptureFlags(Capture->ShowFlags, Capture->ShowFlags);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->CaptureScene();

	FCapturedProjection Snapshot;
	Snapshot.CamLocation = Capture->GetComponentLocation();
	Snapshot.CamRight = Capture->GetRightVector();
	Snapshot.CamUp = Capture->GetUpVector();
	Snapshot.CamForward = Capture->GetForwardVector();
	Snapshot.Focus = LastCaptureFocus;
	Snapshot.OrthoWidth = Capture->OrthoWidth;
	Snapshot.bValid = true;

	if (bFirstCapture)
	{
		State.DisplayedProj = Snapshot;
		State.bPending = false;
		bHasCapturedOnce = true;
		++CaptureSerial;
	}
	else
	{
		State.bPending = true;
		State.PendingProj = Snapshot;
		State.PendingCaptureFrame = GFrameCounter;
	}
}

UTextureRenderTarget2D* AUIMapCapture::GetOrCaptureMap()
{
	if (!bHasCapturedOnce || !IsValid(MapRenderTarget.Get()))
	{
		if (Capture) Capture->OrthoWidth = MapBoundsWidth;
		CaptureNow();
	}
	return MapRenderTarget.Get();
}

bool AUIMapCapture::UpdateForPawn(const APawn* Pawn, const FVector& WorldPanOffset, bool bForceRecapture)
{
	if (!bFollowLocalPlayer || !Pawn || !Capture) return false;

	if (State.bPending)
	{
		if (GFrameCounter >= State.PendingCaptureFrame + SwapFrameDelay)
		{
			Swap(MapRenderTarget, BackBuffer);
			State.DisplayedProj = State.PendingProj;
			State.bPending = false;
			++CaptureSerial;
			return true;
		}
		return false;
	}

	const FVector Focus = Pawn->GetActorLocation() + WorldPanOffset;
	const FVector SurfaceUp = Pawn->GetActorUpVector().GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);

	const float SolarBlend = FMath::GetMappedRangeValueClamped(
		FVector2f(SolarBlendStartWidth, FMath::Max(SolarBlendStartWidth + 1.f, SolarBlendEndWidth)),
		FVector2f(0.f, 1.f),
		MapBoundsWidth);
	const FVector Up = FMath::Lerp(SurfaceUp, FVector::UpVector, SolarBlend).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);

	const float RelativeScaleDelta = LastCapturedBoundsWidth > 1.f
		? FMath::Abs(MapBoundsWidth - LastCapturedBoundsWidth) / LastCapturedBoundsWidth
		: 1.f;
	const bool bBoundsChanged = !bHasCapturedOnce || RelativeScaleDelta > 0.01f;
	const float MoveThreshold = FMath::Max(100.f, FMath::Min(RecaptureMoveThreshold, MapBoundsWidth * 0.04f));
	const bool bMovedFar = !bHasCapturedOnce || FVector::DistSquared(Focus, LastCaptureFocus) >= FMath::Square(MoveThreshold);
	const bool bTilted = !bHasCapturedOnce || (Up | LastCaptureUp) < RecaptureUpDotThreshold;

	if (!bForceRecapture && !bBoundsChanged && !bMovedFar && !bTilted)
	{
		return false;
	}

	// Keep North stable across frames on a 3D spherical asteroid, blending to world +X at solar scale.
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
	if (SolarBlend > 0.f)
	{
		const FVector EclipticNorth = FVector::VectorPlaneProject(FVector::ForwardVector, Up).GetSafeNormal(UE_SMALL_NUMBER, North);
		North = FMath::Lerp(North, EclipticNorth, SolarBlend * 0.25f).GetSafeNormal(UE_SMALL_NUMBER, North);
	}
	ReferenceNorth = North;

	const float EffectiveDistance = GetEffectiveCaptureDistance();
	const FVector CameraLocation = Focus + Up * EffectiveDistance;
	const FRotator CameraRotation = FRotationMatrix::MakeFromXZ(-Up, North).Rotator();

	Capture->OrthoWidth = MapBoundsWidth;
	Capture->SetWorldLocationAndRotation(CameraLocation, CameraRotation);
	Capture->UpdateComponentToWorld();

	LastCaptureFocus = Focus;
	LastCaptureUp = Up;
	LastCapturedBoundsWidth = MapBoundsWidth;

	const bool bWasFirst = !bHasCapturedOnce || !State.DisplayedProj.bValid;
	CaptureNow();
	return bWasFirst;
}
