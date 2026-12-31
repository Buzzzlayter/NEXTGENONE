#include "Gameplay/Building/NGBuildIconRenderer.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/Image.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicItemCaptureActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "TextureResource.h"
#include "UObject/Package.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "StaticMeshCompiler.h"
#endif

namespace
{
	constexpr int32 DefaultIconSize = 256;
	constexpr float StudioFOV = 32.f;
	constexpr float StudioFillRatio = 0.78f;
	constexpr float BackgroundDepthThreshold = 45000.f;
	const FVector StudioWorldOrigin(0.f, 0.f, -50000.f);
	const FRotator StudioMeshRotation(-18.f, -38.f, 0.f);
}

UNGBuildIconRenderer* UNGBuildIconRenderer::Get(const UObject* WorldContextObject)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UNGBuildIconRenderer>() : nullptr;
}

bool UNGBuildIconRenderer::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer)) return false;
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !IsRunningDedicatedServer() && World->GetNetMode() != NM_DedicatedServer;
}

void UNGBuildIconRenderer::Deinitialize()
{
	ClearCache();
	DestroyCaptureStudio();
	Super::Deinitialize();
}

void UNGBuildIconRenderer::ClearCache()
{
	Cache.Reset();
}

ADynamicItemCaptureActor* UNGBuildIconRenderer::EnsureCaptureStudio()
{
	if (IsValid(CaptureStudio)) return CaptureStudio;
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	UClass* StudioClass = LoadClass<ADynamicItemCaptureActor>(nullptr, TEXT("/DynamicItemCapture/BP_DynamicItemCapture.BP_DynamicItemCapture_C"));
	if (!StudioClass) StudioClass = ADynamicItemCaptureActor::StaticClass();

	FActorSpawnParameters Params;
	Params.Name = MakeUniqueObjectName(World, StudioClass, TEXT("NGBuildIconStudio"));
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;

	CaptureStudio = World->SpawnActor<ADynamicItemCaptureActor>(StudioClass, StudioWorldOrigin, FRotator::ZeroRotator, Params);
	if (!CaptureStudio) return nullptr;

	CaptureStudio->IconSize = FVector2D(DefaultIconSize, DefaultIconSize);

	if (CaptureStudio->StaticMeshComponent)
	{
		CaptureStudio->StaticMeshComponent->SetVisibility(false, true);
		CaptureStudio->StaticMeshComponent->SetHiddenInGame(true);
		CaptureStudio->StaticMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (CaptureStudio->SkyMeshComponent)
	{
		CaptureStudio->SkyMeshComponent->SetVisibility(false, true);
		CaptureStudio->SkyMeshComponent->SetHiddenInGame(true);
		CaptureStudio->SkyMeshComponent->SetCastShadow(false);
		CaptureStudio->SkyMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (CaptureStudio->ExponentialHeightFogComponent)
	{
		CaptureStudio->ExponentialHeightFogComponent->SetVisibility(false, true);
	}
	if (CaptureStudio->SkyLightComponent)
	{
		CaptureStudio->SkyLightComponent->SetVisibility(false, true);
		CaptureStudio->SkyLightComponent->SetCastShadows(false);
	}
	if (CaptureStudio->DirectionalLightComponent)
	{
		CaptureStudio->DirectionalLightComponent->SetIntensity(4.5f);
		CaptureStudio->DirectionalLightComponent->SetCastShadows(false);
		CaptureStudio->DirectionalLightComponent->SetLightColor(FLinearColor(1.f, 0.98f, 0.95f));
		CaptureStudio->DirectionalLightComponent->SetRelativeRotation(FRotator(-35.f, 35.f, 0.f));
		CaptureStudio->DirectionalLightComponent->SetAtmosphereSunLight(false);
	}

	FillLight = NewObject<UDirectionalLightComponent>(CaptureStudio);
	FillLight->SetupAttachment(CaptureStudio->GetRootComponent());
	FillLight->SetIntensity(2.2f);
	FillLight->SetCastShadows(false);
	FillLight->SetLightColor(FLinearColor(0.75f, 0.88f, 1.f));
	FillLight->SetRelativeRotation(FRotator(25.f, -135.f, 0.f));
	FillLight->SetAtmosphereSunLight(false);
	FillLight->RegisterComponent();

	if (USceneCaptureComponent2D* SC = CaptureStudio->SceneCaptureComponent)
	{
		SC->bCaptureEveryFrame = false;
		SC->bCaptureOnMovement = false;
		SC->FOVAngle = StudioFOV;
		SC->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		SC->ShowFlags.SetAtmosphere(false);
		SC->ShowFlags.SetFog(false);
		SC->ShowFlags.SetVolumetricFog(false);
		SC->ShowFlags.SetMotionBlur(false);
		SC->ShowFlags.SetBloom(false);
		SC->ShowFlags.SetEyeAdaptation(false);
		SC->ShowFlags.SetTemporalAA(false);
		SC->PostProcessBlendWeight = 1.f;
		SC->PostProcessSettings.bOverride_AutoExposureMethod = true;
		SC->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		SC->PostProcessSettings.bOverride_AutoExposureBias = true;
		SC->PostProcessSettings.AutoExposureBias = 0.f;
	}

	ColorRT = UKismetRenderingLibrary::CreateRenderTarget2D(
		CaptureStudio, DefaultIconSize, DefaultIconSize, RTF_RGBA8_SRGB, FLinearColor(0.f, 0.f, 0.f, 0.f), false);
	DepthRT = UKismetRenderingLibrary::CreateRenderTarget2D(
		CaptureStudio, DefaultIconSize, DefaultIconSize, RTF_RGBA16f, FLinearColor(100000.f, 0.f, 0.f, 1.f), false);

	return CaptureStudio;
}

void UNGBuildIconRenderer::DestroyCaptureStudio()
{
	PartPool.Reset();
	ColorRT = nullptr;
	DepthRT = nullptr;
	FillLight = nullptr;
	if (IsValid(CaptureStudio))
	{
		CaptureStudio->Destroy();
	}
	CaptureStudio = nullptr;
}

bool UNGBuildIconRenderer::CaptureDefinitionPixels(const UNGBuildDefinition* Definition, TArray<FColor>& OutPixels)
{
	if (!Definition || !Definition->IsUsable()) return false;

	ADynamicItemCaptureActor* Studio = EnsureCaptureStudio();
	if (!Studio || !Studio->SceneCaptureComponent || !Studio->SceneHelperComponent || !ColorRT || !DepthRT) return false;

	const FBox Bounds = Definition->GetBounds();
	if (!Bounds.IsValid) return false;

	const FVector Center = Bounds.GetCenter();
	const FVector Extent = Bounds.GetExtent();
	const float Radius = FMath::Max(10.f, Extent.Size());

	while (PartPool.Num() < Definition->Parts.Num())
	{
		auto* PartMesh = NewObject<UStaticMeshComponent>(Studio);
		PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PartMesh->SetCastShadow(false);
		PartMesh->SetHiddenInGame(false);
		PartMesh->SetupAttachment(Studio->SceneHelperComponent);
		PartMesh->RegisterComponent();
		PartPool.Add(PartMesh);
	}

	Studio->SceneCaptureComponent->ClearShowOnlyComponents();
	Studio->SceneHelperComponent->SetRelativeLocation(FVector::ZeroVector);
	Studio->SceneHelperComponent->SetRelativeRotation(StudioMeshRotation);
	Studio->SceneHelperComponent->SetRelativeScale3D(FVector::OneVector);

	bool bHasMesh = false;
	for (int32 Index = 0; Index < PartPool.Num(); ++Index)
	{
		UStaticMeshComponent* Comp = PartPool[Index];
		if (!Comp) continue;
		if (Index < Definition->Parts.Num())
		{
			UStaticMesh* Mesh = Definition->Parts[Index].ResolveMesh();
			if (Mesh)
			{
				Mesh->WaitForPendingInitOrStreaming();
				bHasMesh = true;
			}
			Comp->SetStaticMesh(Mesh);
			FTransform Centered = Definition->Parts[Index].Transform;
			Centered.AddToTranslation(-Center);
			Comp->SetRelativeTransform(Centered);
			Comp->SetHiddenInGame(false);
			Comp->SetVisibility(Mesh != nullptr, true);
			Comp->MarkRenderStateDirty();
			if (Mesh)
			{
				Studio->SceneCaptureComponent->ShowOnlyComponent(Comp);
			}
		}
		else
		{
			Comp->SetStaticMesh(nullptr);
			Comp->SetVisibility(false, true);
		}
	}

	if (!bHasMesh) return false;

#if WITH_EDITOR
	FStaticMeshCompilingManager::Get().FinishAllCompilation();
#endif

	const float HalfFovRad = FMath::DegreesToRadians(StudioFOV * 0.5f);
	const float Distance = (Radius / FMath::Max(0.1f, FMath::Sin(HalfFovRad))) / StudioFillRatio;
	Studio->SceneCaptureComponent->SetRelativeLocation(FVector(-Distance, 0.f, 0.f));
	Studio->SceneCaptureComponent->SetRelativeRotation(FRotator::ZeroRotator);

	if (UWorld* World = GetWorld())
	{
		World->SendAllEndOfFrameUpdates();
	}

	// Pass 1: Tone-mapped LDR studio color.
	Studio->SceneCaptureComponent->CaptureSource = SCS_FinalColorLDR;
	Studio->SceneCaptureComponent->TextureTarget = ColorRT;
	Studio->SceneCaptureComponent->CaptureScene();

	// Pass 2: Scene depth silhouette for exact alpha cutout.
	Studio->SceneCaptureComponent->CaptureSource = SCS_SceneDepth;
	Studio->SceneCaptureComponent->TextureTarget = DepthRT;
	Studio->SceneCaptureComponent->CaptureScene();

	Studio->SceneCaptureComponent->TextureTarget = nullptr;

	for (UStaticMeshComponent* Comp : PartPool)
	{
		if (Comp) Comp->SetVisibility(false, true);
	}

	FTextureRenderTargetResource* ColorRes = ColorRT->GameThread_GetRenderTargetResource();
	FTextureRenderTargetResource* DepthRes = DepthRT->GameThread_GetRenderTargetResource();
	if (!ColorRes || !DepthRes) return false;

	TArray<FColor> ColorPixels;
	TArray<FLinearColor> DepthPixels;
	if (!ColorRes->ReadPixels(ColorPixels) || !DepthRes->ReadLinearColorPixels(DepthPixels)) return false;

	const int32 ExpectedCount = DefaultIconSize * DefaultIconSize;
	if (ColorPixels.Num() != ExpectedCount || DepthPixels.Num() != ExpectedCount) return false;

	OutPixels = MoveTemp(ColorPixels);
	bool bAnyOpaque = false;
	for (int32 i = 0; i < ExpectedCount; ++i)
	{
		if (DepthPixels[i].R > 0.f && DepthPixels[i].R < BackgroundDepthThreshold)
		{
			OutPixels[i].A = 255;
			bAnyOpaque = true;
		}
		else
		{
			OutPixels[i] = FColor(0, 0, 0, 0);
		}
	}
	return bAnyOpaque;
}

FNGBuildRenderedIcon UNGBuildIconRenderer::GetOrRenderIcon(const UNGBuildDefinition* Definition)
{
	if (!Definition || !Definition->IsUsable()) return {};
	if (const FNGBuildRenderedIcon* Existing = Cache.Find(Definition))
	{
		if (Existing->IconTexture)
		{
			return *Existing;
		}
	}

	TArray<FColor> Pixels;
	if (!CaptureDefinitionPixels(Definition, Pixels)) return {};

	UTexture2D* IconTex = UTexture2D::CreateTransient(DefaultIconSize, DefaultIconSize, PF_B8G8R8A8);
	if (!IconTex) return {};

	IconTex->SRGB = true;
	IconTex->LODGroup = TEXTUREGROUP_UI;
	IconTex->Filter = TF_Bilinear;

	if (FTexturePlatformData* PlatformData = IconTex->GetPlatformData(); PlatformData && !PlatformData->Mips.IsEmpty())
	{
		void* MipData = PlatformData->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(MipData, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		PlatformData->Mips[0].BulkData.Unlock();
	}
	IconTex->UpdateResource();

	FNGBuildRenderedIcon Result;
	Result.IconTexture = IconTex;
	Result.RenderTarget = ColorRT;
	Cache.Add(Definition, Result);
	return Result;
}

bool UNGBuildIconRenderer::ApplyIconToImage(const UNGBuildDefinition* Definition, UImage* TargetImage)
{
	if (!Definition || !TargetImage) return false;

	if (!Definition->Icon.IsNull())
	{
		if (UTexture2D* StaticIcon = Definition->Icon.LoadSynchronous())
		{
			TargetImage->SetBrushFromTexture(StaticIcon, false);
			return true;
		}
	}

	const FNGBuildRenderedIcon Rendered = GetOrRenderIcon(Definition);
	if (Rendered.IconTexture)
	{
		TargetImage->SetBrushFromTexture(Rendered.IconTexture, false);
		return true;
	}
	return false;
}

int32 UNGBuildIconRenderer::BakeAllBuildingIcons(const FString& ExportFolder)
{
#if WITH_EDITOR
	FAssetRegistryModule& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	TArray<FAssetData> Assets;
	AssetRegistry.Get().GetAssetsByClass(UNGBuildDefinition::StaticClass()->GetClassPathName(), Assets, true);

	FString CleanFolder = ExportFolder;
	if (!CleanFolder.EndsWith(TEXT("/"))) CleanFolder += TEXT("/");

	int32 BakedCount = 0;
	for (const FAssetData& Data : Assets)
	{
		auto* Definition = Cast<UNGBuildDefinition>(Data.GetAsset());
		if (!Definition || !Definition->IsUsable()) continue;

		TArray<FColor> Pixels;
		if (!CaptureDefinitionPixels(Definition, Pixels)) continue;

		const FString AssetName = TEXT("T_Icon_") + Definition->GetName();
		const FString PackagePath = CleanFolder + AssetName;
		UPackage* Package = CreatePackage(*PackagePath);
		if (!Package) continue;
		Package->FullyLoad();

		UTexture2D* Baked = NewObject<UTexture2D>(Package, *AssetName, RF_Public | RF_Standalone | RF_MarkAsRootSet);
		if (!Baked) continue;

		Baked->Source.Init(DefaultIconSize, DefaultIconSize, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
		Baked->SRGB = true;
		Baked->LODGroup = TEXTUREGROUP_UI;
		Baked->CompressionSettings = TC_EditorIcon;
		Baked->MipGenSettings = TMGS_NoMipmaps;
		Baked->UpdateResource();
		Baked->PostEditChange();
		Baked->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Baked);

		Definition->Icon = Baked;
		Definition->MarkPackageDirty();
		++BakedCount;
	}
	return BakedCount;
#else
	return 0;
#endif
}
