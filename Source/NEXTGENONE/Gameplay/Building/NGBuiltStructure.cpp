#include "Gameplay/Building/NGBuiltStructure.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"

ANGBuiltStructure::ANGBuiltStructure()
{
	bReplicates = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Structure")));
}

void ANGBuiltStructure::Initialize(const UNGBuildDefinition& InDefinition, APlayerState& Builder)
{
	check(HasAuthority() && !HasActorBegunPlay());
	Definition = &InDefinition;
	BuilderState = &Builder;
}

bool ANGBuiltStructure::WasBuiltBy(const APlayerState* Builder) const
{
	return Builder && BuilderState.Get() == Builder;
}

void ANGBuiltStructure::BeginPlay()
{
	Super::BeginPlay();
	RebuildMeshes();
}

void ANGBuiltStructure::RebuildMeshes()
{
	for (UStaticMeshComponent* Mesh : Meshes) Mesh->DestroyComponent();
	Meshes.Reset();
	if (!Definition || !Definition->IsUsable()) return;

	for (const FNGBuildPart& Part : Definition->Parts)
	{
		auto* StaticMesh = Part.ResolveMesh();
		if (!StaticMesh) continue;
		auto* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetStaticMesh(StaticMesh);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetRelativeTransform(Part.Transform);
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}
}

void ANGBuiltStructure::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ANGBuiltStructure, Definition, COND_InitialOnly);
}
