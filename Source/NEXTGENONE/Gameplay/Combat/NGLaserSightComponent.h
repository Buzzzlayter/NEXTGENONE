#pragma once

#include "Components/SpotLightComponent.h"
#include "NGLaserSightComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(ClassGroup=Gameplay, PrioritizeCategories=("Laser Sight"), meta=(BlueprintSpawnableComponent))
class NEXTGENONE_API UNGLaserSightComponent : public USpotLightComponent
{
	GENERATED_BODY()
public:
	static constexpr float MaxProjectionDistance = 10000.f;
	UNGLaserSightComponent();
	void SetTargetPoint(const FVector& Point);
	void UpdateBeam(const FVector& Origin, const FVector& EndPoint, bool bHasSurfaceHit, const FVector& SurfaceNormal = FVector::UpVector);
	void SetLaserActive(bool bActive, bool bLocallyDriven = true);
	bool IsLaserActive() const { return bLaserActive; }
	bool HasSurfaceHit() const { return bCurrentHit; }
	FVector GetCurrentEndPoint() const { return CurrentEndPoint; }
	UStaticMeshComponent* GetBeamMeshComponent() const { return BeamMeshComponent; }
	UStaticMeshComponent* GetDotMeshComponent() const { return DotMeshComponent; }
	UStaticMeshComponent* GetEmitterMeshComponent() const { return EmitterMeshComponent; }
	UPointLightComponent* GetImpactLightComponent() const { return ImpactLightComponent; }

	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=1)) TObjectPtr<UMaterialInterface> BeamMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=2)) TObjectPtr<UMaterialInterface> DotMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=3)) TObjectPtr<UMaterialInterface> EmitterMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=4)) TObjectPtr<UStaticMesh> BeamStaticMesh;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=5)) TObjectPtr<UStaticMesh> DotStaticMesh;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=6)) FLinearColor LaserColor = FLinearColor(1.f, 0.012f, 0.004f, 1.f);
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=7, ClampMin="0.05", Units="cm")) float BeamBaseRadius = 0.32f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=8, ClampMin="0")) float BeamDistanceScale = 0.00028f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=9, ClampMin="0.1", Units="cm")) float BeamMaxRadius = 2.0f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=10, ClampMin="0.1", Units="cm")) float DotBaseRadius = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=11, ClampMin="0")) float DotDistanceScale = 0.0032f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=12, ClampMin="0.5", Units="cm")) float DotMaxRadius = 18.0f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=13, ClampMin="0.1", Units="cm")) float EmitterRadius = 0.55f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=14, ClampMin="0")) float ImpactLightIntensity = 2.2f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=15, ClampMin="5", Units="cm")) float ImpactLightRadius = 28.f;
	UPROPERTY(EditDefaultsOnly, Category="Laser Sight", meta=(DisplayPriority=16, ClampMin="0", ClampMax="1")) float ImpactLightInverseExposureBlend = 0.5f;

protected:
	virtual void OnRegister() override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void EnsureVisualComponents();
	void ApplyMaterialParameters();
	void HideAllVisuals();
	void TraceObservedBeam();
	float GetViewerDistance(const FVector& Point, float FallbackDistance) const;

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BeamMeshComponent;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> DotMeshComponent;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> EmitterMeshComponent;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> ImpactLightComponent;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamDynamicMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DotDynamicMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EmitterDynamicMaterial;
	FVector CurrentEndPoint = FVector::ZeroVector;
	bool bLaserActive = false;
	bool bExternallyDriven = false;
	bool bCurrentHit = false;
};
