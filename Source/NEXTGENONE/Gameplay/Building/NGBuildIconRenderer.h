#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NGBuildIconRenderer.generated.h"

class ADynamicItemCaptureActor;
class UDirectionalLightComponent;
class UImage;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTexture2D;
class UTextureRenderTarget2D;
class UNGBuildDefinition;

USTRUCT(BlueprintType)
struct FNGBuildRenderedIcon
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Building|Icons")
	TObjectPtr<UTexture2D> IconTexture = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Building|Icons")
	TObjectPtr<UTextureRenderTarget2D> RenderTarget = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Building|Icons")
	TObjectPtr<UMaterialInstanceDynamic> Material = nullptr;
};

/**
 * Renders and caches 3D studio icons for UNGBuildDefinition assets using DynamicItemCapture.
 * Supports single-part and multi-part building elements with automatic framing and alpha cutout.
 */
UCLASS()
class NEXTGENONE_API UNGBuildIconRenderer : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UNGBuildIconRenderer* Get(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category="Building|Icons")
	bool ApplyIconToImage(const UNGBuildDefinition* Definition, UImage* TargetImage);

	UFUNCTION(BlueprintCallable, Category="Building|Icons")
	FNGBuildRenderedIcon GetOrRenderIcon(const UNGBuildDefinition* Definition);

	UFUNCTION(BlueprintCallable, Category="Building|Icons")
	void ClearCache();

	/** Editor helper: renders all UNGBuildDefinition assets to static UTexture2D icons and assigns Definition->Icon. */
	UFUNCTION(BlueprintCallable, Category="Building|Icons")
	int32 BakeAllBuildingIcons(const FString& ExportFolder = TEXT("/Game/Gameplay/Building/Icons/"));

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

private:
	ADynamicItemCaptureActor* EnsureCaptureStudio();
	void DestroyCaptureStudio();
	bool CaptureDefinitionPixels(const UNGBuildDefinition* Definition, TArray<FColor>& OutPixels);

	UPROPERTY(Transient)
	TObjectPtr<ADynamicItemCaptureActor> CaptureStudio;

	UPROPERTY(Transient)
	TObjectPtr<UDirectionalLightComponent> FillLight;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> ColorRT;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> DepthRT;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PartPool;

	UPROPERTY(Transient)
	TMap<TObjectPtr<const UNGBuildDefinition>, FNGBuildRenderedIcon> Cache;
};
