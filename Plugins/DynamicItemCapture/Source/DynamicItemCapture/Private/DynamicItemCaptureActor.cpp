
#include "DynamicItemCaptureActor.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/SceneComponent.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Canvas.h"
#if WITH_EDITOR
#include "FileHelpers.h"
#endif

bool FCapturedData::IsValid() const
{
	return RenderTarget && DynamicMaterial && Mesh;
}

ADynamicItemCaptureActor::ADynamicItemCaptureActor()
{
	PrimaryActorTick.bCanEverTick = false;
	IconSize = FVector2D(256.f, 256.f);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(RootComponent);

	DirectionalLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("DirectionalLightComponent"));
	DirectionalLightComponent->SetupAttachment(RootComponent);

	SkyLightComponent = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLightComponent"));
	SkyLightComponent->SetupAttachment(RootComponent);

	ExponentialHeightFogComponent = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("ExponentialHeightFogComponent"));
	ExponentialHeightFogComponent->SetupAttachment(RootComponent);

	SkyMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyMeshComponent"));
	SkyMeshComponent->SetupAttachment(RootComponent);

	SceneCaptureComponent = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("SceneCaptureComponent"));
	SceneCaptureComponent->SetupAttachment(RootComponent);

	SceneCaptureComponent->bCaptureEveryFrame = false;
	SceneCaptureComponent->bCaptureOnMovement = false;
	SceneCaptureComponent->CaptureSource = SCS_SceneColorHDR;
	SceneCaptureComponent->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;

	SceneHelperComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SceneHelper"));
	SceneHelperComponent->SetupAttachment(RootComponent);

	StaticMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticMeshComponent"));
	StaticMeshComponent->SetupAttachment(SceneHelperComponent);
}

FCapturedData ADynamicItemCaptureActor::InitRenderTarget()
{
	FCapturedData CapturedData;
	CapturedData.Mesh = StaticMeshComponent->GetStaticMesh();
	CapturedData.Transform = SceneHelperComponent->GetRelativeTransform();

	const FVector CenterOfMass = StaticMeshComponent->GetCenterOfMass();
	const FVector BoundOrigin = StaticMeshComponent->Bounds.Origin;

	CapturedData.CorrectionLocation = CenterOfMass - BoundOrigin;

	SceneCaptureComponent->ShowOnlyComponent(StaticMeshComponent);
	CapturedData.RenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, IconSize.X, IconSize.Y, RTF_RGBA8_SRGB, FLinearColor::Red, false);
	SceneCaptureComponent->TextureTarget = CapturedData.RenderTarget;

	CapturedData.DynamicMaterial = UKismetMaterialLibrary::CreateDynamicMaterialInstance(this, MaterialInterface);
	CapturedData.DynamicMaterial->SetTextureParameterValue(TextureParameter, CapturedData.RenderTarget);
	ItemsData.Add(CapturedData.Mesh, CapturedData);
	return CapturedData;
}

void ADynamicItemCaptureActor::Capture()
{
	SceneCaptureComponent->CaptureScene();
}

void ADynamicItemCaptureActor::RecaptureMesh(const FCapturedData& Data)
{
	if(Data.IsValid())
	{
		InstallMesh(Data.Mesh);
		SetTextureTarget(Data.RenderTarget);
		SceneHelperComponent->SetRelativeTransform(Data.Transform);
		StaticMeshComponent->SetRelativeLocation(Data.CorrectionLocation);

		Capture();
	}
}

void ADynamicItemCaptureActor::RecaptureAllMeshes()
{
	for (const TTuple<UStaticMesh*, FCapturedData>& Data : ItemsData)
	{
		RecaptureMesh(Data.Value);
	}
}

void ADynamicItemCaptureActor::ApplyTransformForAll(const FTransform& NewTransform)
{
	for(const TTuple<UStaticMesh*, FCapturedData>& Data : ItemsData)
	{
		InstallMesh(Data.Value.Mesh);
		SetTextureTarget(Data.Value.RenderTarget);
		SceneHelperComponent->SetRelativeTransform(NewTransform);
		StaticMeshComponent->SetRelativeLocation(Data.Value.CorrectionLocation);
		UpdateCaptureTransform(Data.Value.Mesh, NewTransform);

		Capture();
	}
}

void ADynamicItemCaptureActor::ResetTransformForAll()
{
	ApplyTransformForAll(FTransform::Identity);
}

void ADynamicItemCaptureActor::InstallMesh(UStaticMesh* Mesh)
{
	StaticMeshComponent->SetStaticMesh(Mesh);
}

UStaticMesh* ADynamicItemCaptureActor::GetMesh() const
{
	return StaticMeshComponent->GetStaticMesh();
}

void ADynamicItemCaptureActor::SetTextureTarget(UTextureRenderTarget2D* RenderTarget)
{
	SceneCaptureComponent->TextureTarget = RenderTarget;
}

void ADynamicItemCaptureActor::UpdateCaptureTransform(UStaticMesh* Mesh, FTransform NewTransform)
{
	FCapturedData* DataPtr = ItemsData.Find(Mesh);
	if(DataPtr)
	{
		DataPtr->Transform = NewTransform;
	}
}

void ADynamicItemCaptureActor::CreateTexturesAndSave(FString ExportPath)
{
#if WITH_EDITOR
	for(const TTuple<UStaticMesh*, FCapturedData>& Data : ItemsData)
	{
		//Make Texture
		const FLinearColor Color = { 0.046875f,0.046875, 0.046875, 1.f };
		UTextureRenderTarget2D* RenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, IconSize.X, IconSize.Y, ETextureRenderTargetFormat::RTF_RGBA8_SRGB, Color, false);
		UCanvas* Canvas;
		FVector2D Size;
		FDrawToRenderTargetContext Context;
		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, RenderTarget, Canvas, Size, Context);

		const FVector2D ScreenPosition{0.f, 0.f};
		const FVector2D CoordinatePosition{0.f, 0.f};
		const FVector2D CoordinateSize{1.f, 1.f};
		const float Rotation = 0.f;
		const FVector2D PivotPoint{0.5f, 0.5f};

		Canvas->K2_DrawMaterial(Data.Value.DynamicMaterial, ScreenPosition, Size, CoordinatePosition, CoordinateSize, Rotation, PivotPoint);

		UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);

		FString MeshName = Data.Key->GetName();
		FString IconName = MakeIconName(MeshName);
		FString ResultPath = ExportPath + IconName;
		UTexture2D* ResultTexture = UKismetRenderingLibrary::RenderTargetCreateStaticTexture2DEditorOnly(Data.Value.RenderTarget, ResultPath, TC_EditorIcon);

		ResultTexture->AdjustMinAlpha = 1.f;
		ResultTexture->AdjustMaxAlpha = 0.f;
		ResultTexture->SRGB = true;
	}
	SaveAndReloadPackages();
#endif
}

FString ADynamicItemCaptureActor::MakeIconName(const FString& MeshName) const
{
	return MeshName.Replace(TEXT("SM_"), TEXT("T_"), ESearchCase::CaseSensitive);
}

bool ADynamicItemCaptureActor::ContainsPathFromName(const FString& Path) const
{
	TArray<UStaticMesh*> Keys;
	ItemsData.GenerateKeyArray(Keys);

	return Keys.ContainsByPredicate([this, Path](const UStaticMesh* Key)
	{
		const FString MeshName = Key->GetName();
		const FString IconName = MakeIconName(MeshName);
		return Path.Contains(IconName);
	});
}

void ADynamicItemCaptureActor::SaveAndReloadPackages() const
{
#if WITH_EDITOR
	//Packaging

	TArray<UPackage*> DirtyPackages;
	TArray<UPackage*> PackagesToSave;
	UEditorLoadingAndSavingUtils::GetDirtyContentPackages(DirtyPackages);

	for(UPackage* Package : DirtyPackages)
	{
		FString PathName =  Package->GetPathName();

		if(ContainsPathFromName(PathName))
		{
			PackagesToSave.Add(Package);
		}
	}

	if(UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, true))
	{
		bool bOutAnyPackagesReloaded;
		FText OutErrorMessage;

		UEditorLoadingAndSavingUtils::ReloadPackages(PackagesToSave, bOutAnyPackagesReloaded, OutErrorMessage);
	}
#endif
}
