#include "Gameplay/Building/NGBuildIconRenderer.h"

#include "Components/Image.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicItemCaptureActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#endif

namespace
{
	constexpr int32 DefaultIconSize = 256;
	constexpr float StudioFOV = 32.f;
	constexpr float StudioFillRatio = 0.78f;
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
	if (CaptureStudio->SceneCaptureComponent)
	{
		CaptureStudio->SceneCaptureComponent->bCaptureEveryFrame = false;
		CaptureStudio->SceneCaptureComponent->bCaptureOnMovement = false;
		CaptureStudio->SceneCaptureComponent->FOVAngle = StudioFOV;
		CaptureStudio->SceneCaptureComponent->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		CaptureStudio->SceneCaptureComponent->CaptureSource = SCS_SceneColorHDR;
	}
	if (CaptureStudio->StaticMeshComponent)
	{
		CaptureStudio->StaticMeshComponent->SetVisibility(false, true);
		CaptureStudio->StaticMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	IconMaterial = CaptureStudio->MaterialInterface;
	if (!IconMaterial)
	{
		IconMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/DynamicItemCapture/Materials/MI_IconRender.MI_IconRender"));
	}
	return CaptureStudio;
}

void UNGBuildIconRenderer::DestroyCaptureStudio()
{
	PartPool.Reset();
	if (IsValid(CaptureStudio))
	{
		CaptureStudio->Destroy();
	}
	CaptureStudio = nullptr;
	IconMaterial = nullptr;
}

FNGBuildRenderedIcon UNGBuildIconRenderer::GetOrRenderIcon(const UNGBuildDefinition* Definition)
{
	if (!Definition || !Definition->IsUsable()) return {};
	if (const FNGBuildRenderedIcon* Existing = Cache.Find(Definition))
	{
		if (Existing->RenderTarget && (Existing->Material || !IconMaterial))
		{
			return *Existing;
		}
	}

	ADynamicItemCaptureActor* Studio = EnsureCaptureStudio();
	if (!Studio || !Studio->SceneCaptureComponent || !Studio->SceneHelperComponent) return {};

	const FBox Bounds = Definition->GetBounds();
	if (!Bounds.IsValid) return {};

	const FVector Center = Bounds.GetCenter();
	const FVector Extent = Bounds.GetExtent();
	const float Radius = FMath::Max(10.f, Extent.Size());

	// Ensure enough pooled static mesh components for all parts of this building element.
	while (PartPool.Num() < Definition->Parts.Num())
	{
		auto* PartMesh = NewObject<UStaticMeshComponent>(Studio);
		PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PartMesh->SetCastShadow(true);
		PartMesh->SetupAttachment(Studio->SceneHelperComponent);
		PartMesh->RegisterComponent();
		PartPool.Add(PartMesh);
	}

	Studio->SceneCaptureComponent->ClearShowOnlyComponents();
	Studio->SceneHelperComponent->SetRelativeLocation(FVector::ZeroVector);
	Studio->SceneHelperComponent->SetRelativeRotation(StudioMeshRotation);
	Studio->SceneHelperComponent->SetRelativeScale3D(FVector::OneVector);

	for (int32 Index = 0; Index < PartPool.Num(); ++Index)
	{
		UStaticMeshComponent* Comp = PartPool[Index];
		if (!Comp) continue;
		if (Index < Definition->Parts.Num())
		{
			const FNGBuildPart& Part = Definition->Parts[Index];
			UStaticMesh* Mesh = Part.ResolveMesh();
			Comp->SetStaticMesh(Mesh);
			FTransform Centered = Part.Transform;
			Centered.AddToTranslation(-Center);
			Comp->SetRelativeTransform(Centered);
			Comp->SetVisibility(Mesh != nullptr, false);
			if (Mesh)
			{
				Studio->SceneCaptureComponent->ShowOnlyComponent(Comp);
			}
		}
		else
		{
			Comp->SetStaticMesh(nullptr);
			Comp->SetVisibility(false, false);
		}
	}

	const float HalfFovRad = FMath::DegreesToRadians(StudioFOV * 0.5f);
	const float Distance = (Radius / FMath::Max(0.1f, FMath::Sin(HalfFovRad))) / StudioFillRatio;
	Studio->SceneCaptureComponent->SetRelativeLocation(FVector(-Distance, 0.f, 0.f));
	Studio->SceneCaptureComponent->SetRelativeRotation(FRotator::ZeroRotator);

	UTextureRenderTarget2D* RT = UKismetRenderingLibrary::CreateRenderTarget2D(
		Studio, DefaultIconSize, DefaultIconSize, RTF_RGBA8_SRGB, FLinearColor(0.f, 0.f, 0.f, 0.f), false);
	if (!RT) return {};

	Studio->SceneCaptureComponent->TextureTarget = RT;
	Studio->SceneCaptureComponent->CaptureScene();
	Studio->SceneCaptureComponent->TextureTarget = nullptr;

	// Hide pooled meshes after capture.
	for (UStaticMeshComponent* Comp : PartPool)
	{
		if (Comp) Comp->SetVisibility(false, false);
	}

	FNGBuildRenderedIcon Result;
	Result.RenderTarget = RT;
	if (IconMaterial)
	{
		Result.Material = UKismetMaterialLibrary::CreateDynamicMaterialInstance(Studio, IconMaterial);
		if (Result.Material)
		{
			const FName ParamName = Studio->TextureParameter.IsNone() ? FName(TEXT("IconAlphaRender")) : Studio->TextureParameter;
			Result.Material->SetTextureParameterValue(ParamName, RT);
		}
	}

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
	if (Rendered.Material)
	{
		TargetImage->SetBrushFromMaterial(Rendered.Material);
		return true;
	}
	if (Rendered.RenderTarget)
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Rendered.RenderTarget);
		Brush.ImageSize = FVector2D(DefaultIconSize, DefaultIconSize);
		TargetImage->SetBrush(Brush);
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

		const FNGBuildRenderedIcon Rendered = GetOrRenderIcon(Definition);
		if (!Rendered.RenderTarget) continue;

		const FString AssetPath = CleanFolder + TEXT("T_Icon_") + Definition->GetName();
		if (UTexture2D* Baked = UKismetRenderingLibrary::RenderTargetCreateStaticTexture2DEditorOnly(
			Rendered.RenderTarget, AssetPath, TC_EditorIcon))
		{
			Baked->SRGB = true;
			Baked->MarkPackageDirty();
			Definition->Icon = Baked;
			Definition->MarkPackageDirty();
			++BakedCount;
		}
	}
	return BakedCount;
#else
	return 0;
#endif
}
