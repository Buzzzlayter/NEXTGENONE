
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "DynamicItemCaptureActor.generated.h"


USTRUCT(BlueprintType)
struct FCapturedData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite)
	UTextureRenderTarget2D* RenderTarget;

	UPROPERTY(BlueprintReadWrite)
	UMaterialInstanceDynamic* DynamicMaterial;

	UPROPERTY(BlueprintReadWrite)
	FTransform Transform;

	UPROPERTY(BlueprintReadWrite)
	FVector CorrectionLocation;

	UPROPERTY(BlueprintReadWrite)
	UStaticMesh* Mesh;

	bool IsValid() const;
};

UCLASS()
class DYNAMICITEMCAPTURE_API ADynamicItemCaptureActor : public AActor
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector2D IconSize;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	UMaterialInterface* MaterialInterface;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName TextureParameter = "IconAlphaRender";

	UPROPERTY(BlueprintReadWrite)
	TMap<UStaticMesh*, FCapturedData> ItemsData;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TObjectPtr<class UDirectionalLightComponent> DirectionalLightComponent;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TObjectPtr<class USkyLightComponent> SkyLightComponent;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TObjectPtr<class UExponentialHeightFogComponent> ExponentialHeightFogComponent;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TObjectPtr<class UStaticMeshComponent> SkyMeshComponent;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TObjectPtr<class USceneCaptureComponent2D> SceneCaptureComponent;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TObjectPtr<class USceneComponent> SceneHelperComponent;

	UPROPERTY(BlueprintReadOnly, EditDefaultsOnly)
	TObjectPtr<class UStaticMeshComponent> StaticMeshComponent;


	ADynamicItemCaptureActor();

	UFUNCTION(BlueprintCallable)
	FCapturedData InitRenderTarget();

	UFUNCTION(BlueprintCallable)
	void Capture();

	UFUNCTION(BlueprintCallable)
	void RecaptureMesh(const FCapturedData& Data);

	UFUNCTION(BlueprintCallable)
	void RecaptureAllMeshes();

	UFUNCTION(BlueprintCallable)
	void ApplyTransformForAll(const FTransform& NewTransform);

	UFUNCTION(BlueprintCallable)
	void ResetTransformForAll();

	UFUNCTION(BlueprintCallable)
	void InstallMesh(UStaticMesh* Mesh);

	UFUNCTION(BlueprintPure)
	UStaticMesh* GetMesh() const;

	UFUNCTION(BlueprintCallable)
	void SetTextureTarget(UTextureRenderTarget2D* RenderTarget);

	UFUNCTION(BlueprintCallable)
	void UpdateCaptureTransform(UStaticMesh* Mesh, FTransform NewTransform);

	UFUNCTION(BlueprintCallable)
	void CreateTexturesAndSave(FString ExportPath);

private:

	FString MakeIconName(const FString& MeshName) const;
	bool ContainsPathFromName(const FString& Path) const;

	void SaveAndReloadPackages() const;
};
