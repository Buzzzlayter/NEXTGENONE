#include "Gameplay/Space/NGPlayableAsteroid.h"

#if WITH_EDITOR
#include "Gameplay/Space/NGPlayableAsteroidMesh.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "IAssetTools.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "PhysicsEngine/BodySetup.h"
#include "ScopedTransaction.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

namespace
{
	const FName TerrainSlot(TEXT("Terrain"));

	void WriteSurface(const FNGPlayableAsteroidMesh& Surface, FMeshDescription& Description, FMeshBuildSettings& Settings)
	{
		Settings.bRecomputeNormals = false;
		Settings.bRecomputeTangents = false;
		Settings.bGenerateLightmapUVs = false;
		Settings.bUseFullPrecisionUVs = true;

		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		auto Positions = Attributes.GetVertexPositions();
		auto Normals = Attributes.GetVertexInstanceNormals();
		auto Tangents = Attributes.GetVertexInstanceTangents();
		auto Signs = Attributes.GetVertexInstanceBinormalSigns();
		auto Colors = Attributes.GetVertexInstanceColors();
		auto UVs = Attributes.GetVertexInstanceUVs();
		UVs.SetNumChannels(1);
		const FPolygonGroupID Group = Description.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TerrainSlot;

		const int32 Count = Surface.Vertices.Num();
		Description.ReserveNewVertices(Count);
		Description.ReserveNewVertexInstances(Count);
		Description.ReserveNewEdges(Count * 3);
		Description.ReserveNewTriangles(Surface.Triangles.Num() / 3);
		Description.ReserveNewPolygons(Surface.Triangles.Num() / 3);
		TArray<FVertexInstanceID> Instances;
		Instances.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVertexID Vertex = Description.CreateVertex();
			Positions[Vertex] = FVector3f(Surface.Vertices[Index]);
			const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertex);
			Instances.Add(Instance);
			Normals[Instance] = FVector3f(Surface.Normals[Index]);
			Tangents[Instance] = FVector3f(Surface.Tangents[Index].TangentX);
			Signs[Instance] = Surface.Tangents[Index].bFlipTangentY ? -1.f : 1.f;
			Colors[Instance] = FVector4f(Surface.Colors[Index]);
			UVs.Set(Instance, 0, FVector2f(Surface.UVs[Index]));
		}
		for (int32 Index = 0; Index < Surface.Triangles.Num(); Index += 3)
		{
			const FVertexInstanceID Corners[] = {Instances[Surface.Triangles[Index]], Instances[Surface.Triangles[Index + 1]],
				Instances[Surface.Triangles[Index + 2]]};
			Description.CreateTriangle(Group, Corners);
		}
	}
}

void ANGPlayableAsteroid::RemoveBakedComponents()
{
	const auto RemoveGenerated = [](UStaticMeshComponent* Component)
	{
		if (!IsValid(Component)) return;
		Component->Modify();
		Component->DestroyComponent();
	};
	for (UInstancedStaticMeshComponent* Component : BakedOutcrops) RemoveGenerated(Component);
	BakedOutcrops.Reset();
	RemoveGenerated(BakedSurface);
	BakedSurface = nullptr;
}

void ANGPlayableAsteroid::Preview()
{
	if (IsTemplate() || !GetWorld() || GetWorld()->WorldType != EWorldType::Editor) return;
	const FScopedTransaction Transaction(NSLOCTEXT("Asteroid", "Preview", "Preview asteroid"));
	Modify();
	Mesh->Modify();
	RemoveBakedComponents();
	BuildMesh(true);
}

void ANGPlayableAsteroid::Bake()
{
	if (IsTemplate() || !GetWorld() || GetWorld()->WorldType != EWorldType::Editor) return;
	if (!Material || CollisionResolution > NaniteResolution || GetActorScale3D().GetAbsMin() < UE_KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogTemp, Error, TEXT("Asteroid Bake requires a material, nonzero scale and Collision Resolution <= Nanite Resolution."));
		return;
	}

	FString PackageName, AssetName;
	const FString Folder = FPackageName::GetLongPackagePath(GetWorld()->GetOutermost()->GetName());
	const FString BaseName = FString::Printf(TEXT("Generated/SM_Asteroid_%d_N%d_C%d_Bake"), Seed, NaniteResolution, CollisionResolution);
	IAssetTools::Get().CreateUniqueAssetName(Folder / BaseName, TEXT(""), PackageName, AssetName);
	UPackage* Package = CreatePackage(*PackageName);
	UStaticMesh* Asset = NewObject<UStaticMesh>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
	Asset->SetNumSourceModels(1);
	Asset->GetStaticMaterials().Emplace(Material.Get(), TerrainSlot, TerrainSlot);
	Asset->SetLightMapCoordinateIndex(0);
	Asset->GetNaniteSettings().bEnabled = true;
	Asset->CreateBodySetup();
	Asset->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
	Asset->GetSectionInfoMap().Set(0, 0, FMeshSectionInfo(0));

	FScopedSlowTask Progress(100.f, NSLOCTEXT("Asteroid", "Bake", "Baking asteroid"));
	Progress.MakeDialog();
	Progress.EnterProgressFrame(10.f, NSLOCTEXT("Asteroid", "Collision", "Generating collision and fallback mesh"));
	FNGPlayableAsteroidMesh Collision;
	GenerateSurface(Collision, CollisionResolution);
	WriteSurface(Collision, *Asset->CreateMeshDescription(0), Asset->GetSourceModel(0).BuildSettings);
	Asset->CommitMeshDescription(0);
	Progress.EnterProgressFrame(35.f, NSLOCTEXT("Asteroid", "Surface", "Generating Nanite source"));
	{
		FNGPlayableAsteroidMesh Detail;
		GenerateSurface(Detail, NaniteResolution);
		WriteSurface(Detail, *Asset->CreateHiResMeshDescription(), Asset->GetHiResSourceModel().BuildSettings);
		Asset->CommitHiResMeshDescription();
	}
	Progress.EnterProgressFrame(45.f, NSLOCTEXT("Asteroid", "Build", "Building Nanite"));
	TArray<FText> Errors;
	Asset->Build(true, &Errors);
	Asset->ClearHiResMeshDescription();
	Asset->ClearMeshDescription(0);
	for (const FText& Error : Errors) UE_LOG(LogTemp, Warning, TEXT("Asteroid Bake: %s"), *Error.ToString());
	Progress.EnterProgressFrame(10.f, NSLOCTEXT("Asteroid", "Save", "Saving asteroid mesh"));
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
	if (!Asset->HasValidNaniteData() || !UPackage::SavePackage(Package, Asset, *Filename, SaveArgs))
	{
		Asset->ClearFlags(RF_Public | RF_Standalone);
		Package->SetDirtyFlag(false);
		UE_LOG(LogTemp, Error, TEXT("Asteroid Bake failed to build Nanite or save %s. Actor unchanged."), *PackageName);
		return;
	}
	FAssetRegistryModule::AssetCreated(Asset);

	const FScopedTransaction Transaction(NSLOCTEXT("Asteroid", "Assign", "Assign baked asteroid"));
	Modify();
	Mesh->Modify();
	RemoveBakedComponents();
	Mesh->ClearAllMeshSections();
	BakedSurface = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transactional);
	BakedSurface->SetupAttachment(Mesh);
	BakedSurface->SetMobility(EComponentMobility::Static);
	BakedSurface->SetStaticMesh(Asset);
	BakedSurface->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	BakedSurface->SetCanEverAffectNavigation(false);
	AddInstanceComponent(BakedSurface);
	BakedSurface->RegisterComponent();
	BuildOutcrops(Collision, true);
	RebuildPlanetNav();
	UE_LOG(LogTemp, Display, TEXT("Asteroid Bake saved %s (Nanite %d, collision %d, %d instance groups). Save the level to keep the assignment."),
		*PackageName, NaniteResolution, CollisionResolution, BakedOutcrops.Num());
}
#endif
