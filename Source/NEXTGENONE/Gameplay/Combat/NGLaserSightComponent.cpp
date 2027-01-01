#include "Gameplay/Combat/NGLaserSightComponent.h"

#include "CollisionQueryParams.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float BasicShapeHalfExtent = 50.f;
	constexpr float BasicShapeHeight = 100.f;

	UStaticMeshComponent* CreateLaserMeshComponent(AActor* OwnerActor, USceneComponent* Parent, UStaticMesh* MeshAsset, bool bWorldSpace)
	{
		auto* Comp = NewObject<UStaticMeshComponent>(OwnerActor, NAME_None, RF_Transient);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCastShadow(false);
		Comp->bAffectDynamicIndirectLighting = false;
		Comp->bAffectDistanceFieldLighting = false;
		Comp->bReceivesDecals = false;
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetAbsolute(bWorldSpace, bWorldSpace, true);
		Comp->SetStaticMesh(MeshAsset);
		Comp->SetVisibility(false);
		Comp->SetupAttachment(Parent);
		Comp->RegisterComponent();
		return Comp;
	}
}

UNGLaserSightComponent::UNGLaserSightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bAllowTickOnDedicatedServer = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	SetAbsolute(false, false, true);
	bAffectsWorld = false;
	SetIntensity(0.f);
	SetCastShadows(false);
	SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder"));
	if (CylinderAsset.Succeeded()) BeamStaticMesh = CylinderAsset.Object;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere"));
	if (SphereAsset.Succeeded()) DotStaticMesh = SphereAsset.Object;
}

void UNGLaserSightComponent::OnRegister()
{
	Super::OnRegister();
	EnsureVisualComponents();
}

void UNGLaserSightComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	if (IsValid(BeamMeshComponent)) BeamMeshComponent->DestroyComponent();
	if (IsValid(DotMeshComponent)) DotMeshComponent->DestroyComponent();
	if (IsValid(EmitterMeshComponent)) EmitterMeshComponent->DestroyComponent();
	if (IsValid(ImpactLightComponent)) ImpactLightComponent->DestroyComponent();
	BeamMeshComponent = nullptr;
	DotMeshComponent = nullptr;
	EmitterMeshComponent = nullptr;
	ImpactLightComponent = nullptr;
	BeamDynamicMaterial = nullptr;
	DotDynamicMaterial = nullptr;
	EmitterDynamicMaterial = nullptr;
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UNGLaserSightComponent::EnsureVisualComponents()
{
	if (IsTemplate() || !GetWorld() || GetNetMode() == NM_DedicatedServer) return;
	AActor* OwnerActor = GetOwner();
	if (!IsValid(OwnerActor)) return;

	if (!IsValid(BeamMeshComponent) && BeamStaticMesh)
	{
		BeamMeshComponent = CreateLaserMeshComponent(OwnerActor, this, BeamStaticMesh, true);
	}
	if (!IsValid(DotMeshComponent) && DotStaticMesh)
	{
		DotMeshComponent = CreateLaserMeshComponent(OwnerActor, this, DotStaticMesh, true);
	}
	if (!IsValid(EmitterMeshComponent) && DotStaticMesh)
	{
		EmitterMeshComponent = CreateLaserMeshComponent(OwnerActor, this, DotStaticMesh, false);
		EmitterMeshComponent->SetWorldScale3D(FVector(EmitterRadius / BasicShapeHalfExtent));
	}
	if (!IsValid(ImpactLightComponent))
	{
		ImpactLightComponent = NewObject<UPointLightComponent>(OwnerActor, NAME_None, RF_Transient);
		ImpactLightComponent->SetAbsolute(true, true, true);
		ImpactLightComponent->SetUseInverseSquaredFalloff(false);
		ImpactLightComponent->SetLightFalloffExponent(3.8f);
		ImpactLightComponent->SetIntensity(ImpactLightIntensity);
		ImpactLightComponent->SetAttenuationRadius(ImpactLightRadius);
		ImpactLightComponent->SetInverseExposureBlend(ImpactLightInverseExposureBlend);
		ImpactLightComponent->SetLightColor(LaserColor);
		ImpactLightComponent->SetIndirectLightingIntensity(0.f);
		ImpactLightComponent->SetVolumetricScatteringIntensity(0.f);
		ImpactLightComponent->SetAffectGlobalIllumination(false);
		ImpactLightComponent->SetSpecularScale(1.f);
		ImpactLightComponent->SetAffectReflection(false);
		ImpactLightComponent->SetAffectTranslucentLighting(false);
		ImpactLightComponent->SetCastShadows(false);
		ImpactLightComponent->SetVisibility(false);
		ImpactLightComponent->SetupAttachment(this);
		ImpactLightComponent->RegisterComponent();
	}

	ApplyMaterialParameters();
}

void UNGLaserSightComponent::ApplyMaterialParameters()
{
	if (IsValid(BeamMeshComponent) && BeamMaterial && !IsValid(BeamDynamicMaterial))
	{
		BeamDynamicMaterial = UMaterialInstanceDynamic::Create(BeamMaterial, this);
		if (BeamDynamicMaterial)
		{
			BeamDynamicMaterial->SetVectorParameterValue(TEXT("LaserColor"), LaserColor);
			BeamMeshComponent->SetMaterial(0, BeamDynamicMaterial);
		}
	}
	if (IsValid(DotMeshComponent) && DotMaterial && !IsValid(DotDynamicMaterial))
	{
		DotDynamicMaterial = UMaterialInstanceDynamic::Create(DotMaterial, this);
		if (DotDynamicMaterial)
		{
			DotDynamicMaterial->SetVectorParameterValue(TEXT("LaserColor"), LaserColor);
			DotMeshComponent->SetMaterial(0, DotDynamicMaterial);
		}
	}
	UMaterialInterface* ResolvedEmitterMat = EmitterMaterial ? EmitterMaterial.Get() : DotMaterial.Get();
	if (IsValid(EmitterMeshComponent) && ResolvedEmitterMat && !IsValid(EmitterDynamicMaterial))
	{
		EmitterDynamicMaterial = UMaterialInstanceDynamic::Create(ResolvedEmitterMat, this);
		if (EmitterDynamicMaterial)
		{
			EmitterDynamicMaterial->SetVectorParameterValue(TEXT("LaserColor"), LaserColor);
			if (!EmitterMaterial)
			{
				EmitterDynamicMaterial->SetScalarParameterValue(TEXT("CoreIntensity"), 4.5f);
				EmitterDynamicMaterial->SetScalarParameterValue(TEXT("HaloIntensity"), 0.35f);
			}
			EmitterMeshComponent->SetMaterial(0, EmitterDynamicMaterial);
		}
	}
}

void UNGLaserSightComponent::HideAllVisuals()
{
	bCurrentHit = false;
	if (IsValid(BeamMeshComponent)) BeamMeshComponent->SetVisibility(false);
	if (IsValid(DotMeshComponent)) DotMeshComponent->SetVisibility(false);
	if (IsValid(EmitterMeshComponent)) EmitterMeshComponent->SetVisibility(false);
	if (IsValid(ImpactLightComponent)) ImpactLightComponent->SetVisibility(false);
}

void UNGLaserSightComponent::SetLaserActive(bool bActive, bool bLocallyDriven)
{
	bLaserActive = bActive;
	bExternallyDriven = bLocallyDriven;

	if (!bActive)
	{
		SetComponentTickEnabled(false);
		HideAllVisuals();
		return;
	}

	EnsureVisualComponents();
	if (IsValid(EmitterMeshComponent))
	{
		EmitterMeshComponent->SetWorldScale3D(FVector(EmitterRadius / BasicShapeHalfExtent));
		EmitterMeshComponent->SetVisibility(true);
	}

	SetComponentTickEnabled(!bLocallyDriven);
	if (!bLocallyDriven)
	{
		TraceObservedBeam();
	}
}

void UNGLaserSightComponent::SetTargetPoint(const FVector& Point)
{
	const FVector Origin = GetComponentLocation();
	const FVector ToTarget = Point - Origin;
	const FVector SurfaceNormal = ToTarget.IsNearlyZero() ? FVector::UpVector : -ToTarget.GetSafeNormal();
	UpdateBeam(Origin, Point, true, SurfaceNormal);
}

void UNGLaserSightComponent::UpdateBeam(const FVector& Origin, const FVector& EndPoint, bool bHasSurfaceHit, const FVector& SurfaceNormal)
{
	EnsureVisualComponents();

	CurrentEndPoint = EndPoint;
	bCurrentHit = bHasSurfaceHit;

	const FVector ToTarget = EndPoint - Origin;
	const float RawDistance = static_cast<float>(ToTarget.Size());
	const float ClampedDistance = FMath::Min(MaxProjectionDistance, RawDistance);
	const FVector BeamDir = RawDistance > KINDA_SMALL_NUMBER ? ToTarget / RawDistance : GetForwardVector();
	const FVector ClampedEnd = Origin + BeamDir * ClampedDistance;
	CurrentEndPoint = ClampedEnd;

	if (IsValid(BeamMeshComponent))
	{
		if (ClampedDistance > 1.f)
		{
			const FVector Midpoint = Origin + BeamDir * (ClampedDistance * 0.5f);
			const float MidViewerDist = GetViewerDistance(Midpoint, ClampedDistance * 0.5f);
			const float Radius = FMath::Clamp(BeamBaseRadius + MidViewerDist * BeamDistanceScale, BeamBaseRadius, BeamMaxRadius);
			const FQuat BeamQuat = FRotationMatrix::MakeFromZ(BeamDir).ToQuat();
			const FVector BeamScale(Radius / BasicShapeHalfExtent, Radius / BasicShapeHalfExtent, ClampedDistance / BasicShapeHeight);
			BeamMeshComponent->SetWorldTransform(FTransform(BeamQuat, Midpoint, BeamScale));
			BeamMeshComponent->SetVisibility(true);
			if (IsValid(BeamDynamicMaterial))
			{
				BeamDynamicMaterial->SetScalarParameterValue(TEXT("BeamLength"), ClampedDistance);
				BeamDynamicMaterial->SetScalarParameterValue(TEXT("HasHit"), bHasSurfaceHit ? 1.f : 0.f);
			}
		}
		else
		{
			BeamMeshComponent->SetVisibility(false);
		}
	}

	const FVector NormalDir = SurfaceNormal.IsNearlyZero() ? -BeamDir : SurfaceNormal.GetSafeNormal();
	const float EndViewerDist = GetViewerDistance(ClampedEnd, ClampedDistance);

	if (IsValid(DotMeshComponent))
	{
		if (bHasSurfaceHit)
		{
			const float DotRadius = FMath::Clamp(DotBaseRadius + EndViewerDist * DotDistanceScale, DotBaseRadius, DotMaxRadius);
			const float SurfaceBias = FMath::Clamp(0.6f + EndViewerDist * 0.0004f, 0.6f, 4.0f);
			DotMeshComponent->SetWorldLocationAndRotation(ClampedEnd + NormalDir * SurfaceBias, FQuat::Identity);
			DotMeshComponent->SetWorldScale3D(FVector(DotRadius / BasicShapeHalfExtent));
			DotMeshComponent->SetVisibility(true);
		}
		else
		{
			DotMeshComponent->SetVisibility(false);
		}
	}

	if (IsValid(ImpactLightComponent))
	{
		if (bHasSurfaceHit)
		{
			ImpactLightComponent->SetWorldLocation(ClampedEnd + NormalDir * 4.5f);
			ImpactLightComponent->SetIntensity(ImpactLightIntensity);
			ImpactLightComponent->SetAttenuationRadius(ImpactLightRadius);
			ImpactLightComponent->SetLightColor(LaserColor);
			ImpactLightComponent->SetVisibility(true);
		}
		else
		{
			ImpactLightComponent->SetVisibility(false);
		}
	}

	if (IsValid(EmitterMeshComponent))
	{
		EmitterMeshComponent->SetWorldScale3D(FVector(EmitterRadius / BasicShapeHalfExtent));
		EmitterMeshComponent->SetVisibility(true);
	}
}

void UNGLaserSightComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bLaserActive || bExternallyDriven)
	{
		SetComponentTickEnabled(false);
		return;
	}
	TraceObservedBeam();
}

void UNGLaserSightComponent::TraceObservedBeam()
{
	UWorld* TargetWorld = GetWorld();
	if (!TargetWorld) return;

	const FVector Origin = GetComponentLocation();
	const FVector TraceDir = GetForwardVector().GetSafeNormal();
	const FVector TraceEnd = Origin + TraceDir * MaxProjectionDistance;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(NGLaserObserved), false);
	if (const AActor* WeaponActor = GetOwner())
	{
		Params.AddIgnoredActor(WeaponActor);
		if (const AActor* PawnOwner = WeaponActor->GetOwner())
		{
			Params.AddIgnoredActor(PawnOwner);
			TArray<AActor*> Attached;
			PawnOwner->GetAttachedActors(Attached);
			Params.AddIgnoredActors(Attached);
		}
	}

	FHitResult Hit;
	const bool bHitSurface = TargetWorld->LineTraceSingleByChannel(Hit, Origin, TraceEnd, ECC_Visibility, Params);
	UpdateBeam(
		Origin,
		bHitSurface ? Hit.ImpactPoint : TraceEnd,
		bHitSurface,
		bHitSurface ? Hit.ImpactNormal : -TraceDir);
}

float UNGLaserSightComponent::GetViewerDistance(const FVector& Point, float FallbackDistance) const
{
	if (const UWorld* TargetWorld = GetWorld())
	{
		if (const APlayerController* PC = TargetWorld->GetFirstPlayerController())
		{
			FVector ViewLocation;
			FRotator ViewRotation;
			PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
			return static_cast<float>(FVector::Dist(ViewLocation, Point));
		}
	}
	return FallbackDistance;
}
