#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildPlacement.h"
#include "Gameplay/Building/NGBuiltStructure.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "Animation/AnimMontage.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameplayTags/NGGameplayTags.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Input/PlayerInputSubsystem.h"
#include "InputMappingContext.h"
#include "Inventory/NGInventoryManagerComponent.h"
#include "Net/UnrealNetwork.h"

UNGBuildComponent::UNGBuildComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 1.f / 30.f;
}

void UNGBuildComponent::BeginPlay()
{
	Super::BeginPlay();
	OnRep_State();
}

void UNGBuildComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	BindInventory(nullptr);
	ClearPreview();
	RefreshMappingContext();
	Super::EndPlay(Reason);
}

void UNGBuildComponent::BindInventory(UNGInventoryManagerComponent* NewInventory)
{
	if (Inventory.Get() == NewInventory) return;
	if (auto* Previous = Inventory.Get()) Previous->OnInventoryChanged.RemoveDynamic(this, &ThisClass::InventoryChanged);
	Inventory = NewInventory;
	if (NewInventory) NewInventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::InventoryChanged);
	RefreshMappingContext();
	InventoryChanged();
}

bool UNGBuildComponent::HasBuildingTool() const
{
	if (!Inventory.IsValid()) return false;
	for (const auto* Item : Inventory->GetAllItems())
	{
		const auto* Fragment = Item->FindFragmentByClass<UNGInventoryFragment_Construction>();
		if (Fragment && Fragment->bEnablesBuilding) return true;
	}
	return false;
}

TArray<UNGBuildDefinition*> UNGBuildComponent::GetAvailableBlueprints() const
{
	TArray<UNGBuildDefinition*> Blueprints;
	if (!Inventory.IsValid()) return Blueprints;
	for (const auto* Item : Inventory->GetAllItems())
	{
		if (const auto* Fragment = Item->FindFragmentByClass<UNGInventoryFragment_Construction>())
			for (UNGBuildDefinition* Blueprint : Fragment->Blueprints)
				if (Blueprint && Blueprint->IsUsable()) Blueprints.AddUnique(Blueprint);
	}
	return Blueprints;
}

bool UNGBuildComponent::CanKeepMode() const
{
	const auto* Pawn = Cast<ANextgenoneCharacter>(GetOwner());
	return Pawn && Pawn->GetController() && Pawn->GetPlayerState() && Pawn->GetHealth() > 0.f
		&& Pawn->CharacterStateMachine->IsGameplayReady(TAG_NGAlive)
		&& Pawn->GetMovementState() != EALSMovementState::Ragdoll
		&& HasBuildingTool();
}

bool UNGBuildComponent::CanExecute(ENGBuildAction Action) const
{
	if (Action == ENGBuildAction::Close) return State.bActive;
	if (Action == ENGBuildAction::Toggle) return State.bActive || CanKeepMode();
	return State.bActive && CanKeepMode();
}

bool UNGBuildComponent::Execute(ENGBuildAction Action)
{
	if (!GetOwner()->HasAuthority() || !CanExecute(Action)) return false;
	if (Action == ENGBuildAction::Close || (Action == ENGBuildAction::Toggle && State.bActive))
	{
		ResetMode();
		return true;
	}

	if (Action == ENGBuildAction::Place || Action == ENGBuildAction::Demolish || Action == ENGBuildAction::Undo)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now < NextServerAction) return false;
		NextServerAction = Now + .1;
	}
	switch (Action)
	{
	case ENGBuildAction::Toggle:
		State.bActive = true;
		{
			const auto Available = GetAvailableBlueprints();
			State.Blueprint = Available.IsEmpty() ? nullptr : Available[0];
		}
		PublishState();
		return true;
	case ENGBuildAction::Place: return Place();
	case ENGBuildAction::Demolish: return Demolish();
	case ENGBuildAction::Undo: return Undo();
	case ENGBuildAction::Rotate:
		State.QuarterTurns = (State.QuarterTurns + 1) % 4;
		break;
	case ENGBuildAction::NextBlueprint:
	{
		const auto Available = GetAvailableBlueprints();
		if (Available.IsEmpty()) return false;
		const int32 Current = Available.IndexOfByPredicate([this](const UNGBuildDefinition* Entry) { return Entry == State.Blueprint; });
		State.Blueprint = Available[(Current + 1) % Available.Num()];
		break;
	}
	default: return false;
	}
	PublishState();
	return true;
}

void UNGBuildComponent::ChooseBlueprint(const UNGBuildDefinition* Blueprint)
{
	if (State.bActive && Blueprint && CastChecked<APawn>(GetOwner())->IsLocallyControlled()) ServerChooseBlueprint(Blueprint);
}

void UNGBuildComponent::ServerChooseBlueprint_Implementation(const UNGBuildDefinition* Blueprint)
{
	if (!Blueprint || Blueprint == State.Blueprint || !CanExecute(ENGBuildAction::NextBlueprint)) return;
	if (!GetAvailableBlueprints().ContainsByPredicate([Blueprint](const UNGBuildDefinition* Entry) { return Entry == Blueprint; })) return;
	State.Blueprint = Blueprint;
	PublishState();
}

bool UNGBuildComponent::Place()
{
	const UNGBuildDefinition* Blueprint = State.Blueprint;
	if (!Blueprint || !GetAvailableBlueprints().ContainsByPredicate([Blueprint](const UNGBuildDefinition* Entry) { return Entry == Blueprint; }))
		return false;
	auto& Pawn = *CastChecked<APawn>(GetOwner());
	const FNGBuildPlacement Placement = FNGBuildPlacement::Find(Pawn, *Blueprint, State.QuarterTurns);
	if (!Placement.bCanPlace) return false;
	auto* Structure = GetWorld()->SpawnActorDeferred<ANGBuiltStructure>(ANGBuiltStructure::StaticClass(),
		Placement.Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Structure) return false;
	Structure->Initialize(*Blueprint, *Pawn.GetPlayerState());
	Structure->FinishSpawning(Placement.Transform);
	if (Placements.Num() >= 32) Placements.RemoveAt(0);
	Placements.Add(Structure);
	if (PlacementMontage && !PlacementMontage->HasRootMotion()) MulticastPlayPlacement();
	return true;
}

bool UNGBuildComponent::Demolish()
{
	const auto& Pawn = *CastChecked<APawn>(GetOwner());
	FHitResult Hit;
	if (!FNGBuildPlacement::TraceView(Pawn, Hit)) return false;
	auto* Structure = Cast<ANGBuiltStructure>(Hit.GetActor());
	return Structure && Structure->WasBuiltBy(Pawn.GetPlayerState()) && Structure->Destroy();
}

bool UNGBuildComponent::Undo()
{
	const auto& Pawn = *CastChecked<APawn>(GetOwner());
	while (!Placements.IsEmpty())
	{
		auto* Structure = Placements.Pop().Get();
		if (Structure && Structure->WasBuiltBy(Pawn.GetPlayerState())) return Structure->Destroy();
	}
	return false;
}

void UNGBuildComponent::MulticastPlayPlacement_Implementation()
{
	auto* Character = CastChecked<ANextgenoneCharacter>(GetOwner());
	if (!IsNetMode(NM_DedicatedServer) && !Character->IsDead() && PlacementMontage && !PlacementMontage->HasRootMotion())
		Character->PlayAnimMontage(PlacementMontage);
}

void UNGBuildComponent::InventoryChanged()
{
	if (State.bActive && GetOwner()->HasAuthority())
	{
		if (!CanKeepMode()) { ResetMode(); return; }
		const auto Available = GetAvailableBlueprints();
		if (!Available.ContainsByPredicate([this](const UNGBuildDefinition* Entry) { return Entry == State.Blueprint; }))
		{
			State.Blueprint = Available.IsEmpty() ? nullptr : Available[0];
			PublishState();
			return;
		}
	}
	OnBuildStateChanged.Broadcast();
}

void UNGBuildComponent::ResetMode()
{
	State = {};
	Placements.Reset();
	PublishState();
}

void UNGBuildComponent::PublishState()
{
	GetOwner()->ForceNetUpdate();
	OnRep_State();
}

void UNGBuildComponent::OnRep_State()
{
	const bool bLocal = CastChecked<APawn>(GetOwner())->IsLocallyControlled();
	SetComponentTickEnabled(State.bActive && (bLocal || GetOwner()->HasAuthority()));
	if (!State.bActive || !bLocal) ClearPreview();
	RefreshMappingContext();
	CastChecked<ANextgenoneCharacter>(GetOwner())->ApplyCombatPresentation();
	OnBuildStateChanged.Broadcast();
}

void UNGBuildComponent::RefreshMappingContext()
{
	const auto* Controller = Cast<APlayerController>(CastChecked<APawn>(GetOwner())->GetController());
	const auto* Player = Controller ? Controller->GetLocalPlayer() : nullptr;
	auto* Desired = State.bActive && Inventory.IsValid() && BuildMappingContext && Player
		? Player->GetSubsystem<UPlayerInputSubsystem>() : nullptr;
	if (Desired == InputSubsystem.Get()) return;
	if (auto* Previous = InputSubsystem.Get()) Previous->ReleaseMappingContext(MappingHandle);
	InputSubsystem = Desired;
	MappingHandle = Desired ? Desired->AcquireMappingContext(this, BuildMappingContext, 50, true) : FGuid();
}

void UNGBuildComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (GetOwner()->HasAuthority() && State.bActive && !CanKeepMode()) { ResetMode(); return; }
	if (CastChecked<APawn>(GetOwner())->IsLocallyControlled()) UpdatePreview();
	else ClearPreview();
}

void UNGBuildComponent::UpdatePreview()
{
	const auto* Blueprint = State.Blueprint.Get();
	if (PreviewDefinition.Get() != Blueprint || (!Blueprint && PreviewRoot)) ClearPreview();
	if (!Blueprint || !Blueprint->IsUsable()) return;
	if (!PreviewRoot)
	{
		PreviewDefinition = Blueprint;
		PreviewRoot = NewObject<USceneComponent>(GetOwner());
		PreviewRoot->RegisterComponent();
		for (const FNGBuildPart& Part : Blueprint->Parts)
		{
			auto* StaticMesh = Part.ResolveMesh();
			if (!StaticMesh) continue;
			auto* Mesh = NewObject<UStaticMeshComponent>(GetOwner());
			Mesh->SetStaticMesh(StaticMesh);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCastShadow(false);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetupAttachment(PreviewRoot);
			Mesh->SetRelativeTransform(Part.Transform);
			Mesh->RegisterComponent();
			PreviewMeshes.Add(Mesh);
		}
	}

	const auto Placement = FNGBuildPlacement::Find(*CastChecked<APawn>(GetOwner()), *Blueprint, State.QuarterTurns);
	bValidPlacement = Placement.bCanPlace;
	PreviewRoot->SetVisibility(Placement.bHasTarget && (bValidPlacement || InvalidPreviewMaterial), true);
	if (!Placement.bHasTarget) return;
	PreviewRoot->SetWorldTransform(Placement.Transform);
	UMaterialInterface* Material = bValidPlacement ? ValidPreviewMaterial.Get() : InvalidPreviewMaterial.Get();
	for (UStaticMeshComponent* Mesh : PreviewMeshes)
		if (Mesh->GetOverlayMaterial() != Material) Mesh->SetOverlayMaterial(Material);
}

void UNGBuildComponent::ClearPreview()
{
	for (UStaticMeshComponent* Mesh : PreviewMeshes) Mesh->DestroyComponent();
	PreviewMeshes.Reset();
	if (PreviewRoot) PreviewRoot->DestroyComponent();
	PreviewRoot = nullptr;
	PreviewDefinition.Reset();
	bValidPlacement = false;
}

void UNGBuildComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UNGBuildComponent, State);
}
