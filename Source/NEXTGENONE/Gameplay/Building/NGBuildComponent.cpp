#include "Gameplay/Building/NGBuildComponent.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildPreferences.h"
#include "Gameplay/Building/NGBuildPlacement.h"
#include "Gameplay/Building/NGBuildSurface.h"
#include "Gameplay/Building/NGBuiltStructure.h"
#include "Gameplay/Interaction/NGItemPickup.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/StateMachine/NGCharacterStateMachineComponent.h"
#include "Animation/AnimMontage.h"
#include "AbilitySystem/NGAbilitySystem.h"
#include "Gameplay/Building/NGBuildTags.h"
#include "Gameplay/Building/NGFastBuilding.h"
#include "GameFramework/Controller.h"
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
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float DefaultPreviewInterpSpeed = 18.f;
	constexpr TCHAR PreviewSpeedName[] = TEXT("ng.Build.PreviewInterpSpeed");
	TAutoConsoleVariable<float> CVarBuildPreviewInterpSpeed(
		PreviewSpeedName,
		DefaultPreviewInterpSpeed,
		TEXT("Visual interpolation speed for building preview ghost (0 = instant)"),
		ECVF_Default);
}

UNGBuildComponent::UNGBuildComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 0.f;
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
			State.Blueprint = ResolvePreferredBlueprint(Available);
			LastSelectedBlueprint = State.Blueprint;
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
		LastSelectedBlueprint = State.Blueprint;
		break;
	}
	default: return false;
	}
	PublishState();
	return true;
}

const UNGBuildDefinition* UNGBuildComponent::ResolvePreferredBlueprint(const TArray<UNGBuildDefinition*>& Available) const
{
	if (Available.IsEmpty()) return nullptr;
	if (const auto* Pawn = Cast<APawn>(GetOwner()); Pawn && Pawn->IsLocallyControlled())
	{
		if (const auto* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			const FString LastBlock = NGBuildPreferences::Read(PC->GetLocalPlayer(), TEXT("Block"));
			if (!LastBlock.IsEmpty())
			{
				for (const UNGBuildDefinition* Entry : Available)
				{
					if (Entry && Entry->GetPathName() == LastBlock) return Entry;
				}
			}
		}
	}
	if (const UNGBuildDefinition* Remembered = LastSelectedBlueprint.Get())
	{
		if (Available.ContainsByPredicate([Remembered](const UNGBuildDefinition* Entry) { return Entry == Remembered; }))
		{
			return Remembered;
		}
	}
	return Available[0];
}

void UNGBuildComponent::ChooseBlueprint(const UNGBuildDefinition* Blueprint)
{
	if (!State.bActive || !Blueprint || !CastChecked<APawn>(GetOwner())->IsLocallyControlled()) return;
	if (Blueprint == GetSelectedBlueprint()) return;
	if (!GetOwner()->HasAuthority())
	{
		PendingBlueprint = Blueprint;
		ResetBrush();
		if (const auto* PC = Cast<APlayerController>(CastChecked<APawn>(GetOwner())->GetController()))
		{
			NGBuildPreferences::Remember(PC->GetLocalPlayer(), TEXT("Block"), Blueprint->GetPathName());
		}
	}
	ServerChooseBlueprint(Blueprint);
	if (!GetOwner()->HasAuthority())
	{
		OnBuildStateChanged.Broadcast();
	}
}

void UNGBuildComponent::ServerChooseBlueprint_Implementation(const UNGBuildDefinition* Blueprint)
{
	if (!Blueprint || Blueprint == State.Blueprint || !CanExecute(ENGBuildAction::NextBlueprint)) return;
	if (!GetAvailableBlueprints().ContainsByPredicate([Blueprint](const UNGBuildDefinition* Entry) { return Entry == Blueprint; })) return;
	State.Blueprint = Blueprint;
	LastSelectedBlueprint = Blueprint;
	PublishState();
}

void UNGBuildComponent::RotateBlock(int32 Direction)
{
	if (!State.bActive || bHolding || Direction == 0) return;
	SnapAnchor.bLocked = SnapAnchor.Target.IsValid();
	RotationOffset = (RotationOffset + FMath::Clamp(Direction, -24, 24) * (RotationStep / 15) + 144) % 24;
	CandidateIndex = 0;
	UpdatePreview();
}

void UNGBuildComponent::CycleRotationStep()
{
	if (!State.bActive || bHolding) return;
	RotationStep = RotationStep == 90 ? 15 : (RotationStep == 45 ? 90 : RotationStep + 15);
}

void UNGBuildComponent::ShiftBlock(int32 Direction)
{
	const UNGBuildDefinition* Blueprint = GetSelectedBlueprint();
	if (!State.bActive || bHolding || !Blueprint || Direction == 0) return;
	const int32 MinStep = NGBuildSurface::IsLargeAssembly(*Blueprint) ? 0 : (Blueprint->bGenerateSupportLegs ? -5 : -2);
	const int32 MaxStep = 6;
	DepthSteps = FMath::Clamp(DepthSteps + (Direction > 0 ? -1 : 1), MinStep, MaxStep);
	UpdatePreview();
}

void UNGBuildComponent::CycleCandidate(int32 Direction)
{
	if (!State.bActive || bHolding || !IsSnappingEnabled() || CandidateCount < 2) return;
	SnapAnchor.bLocked = false;
	CandidateIndex = (CandidateIndex + CandidateCount + (Direction < 0 ? -1 : 1)) % CandidateCount;
	UpdatePreview();
}

bool UNGBuildComponent::IsSnappingEnabled() const
{
	const UNGBuildDefinition* Blueprint = GetSelectedBlueprint();
	return Blueprint ? Blueprint->UsesSnap(bSnap) : bSnap;
}

void UNGBuildComponent::ToggleSnapping()
{
	const UNGBuildDefinition* Blueprint = GetSelectedBlueprint();
	if (!State.bActive || bHolding || (Blueprint && !Blueprint->CanToggleSnap())) return;
	SnapAnchor = {};
	bSnap = !bSnap;
	CandidateIndex = 0;
	UpdatePreview();
}

bool UNGBuildComponent::CaptureView(FNGBuildCommand& Command) const
{
	const auto* Pawn = CastChecked<APawn>(GetOwner());
	if (!State.bActive || !Pawn->IsLocallyControlled() || !Pawn->GetController()) return false;
	FRotator ViewRotation;
	Pawn->GetController()->GetPlayerViewPoint(Command.Origin, ViewRotation);
	Command.Direction = ViewRotation.Vector();
	Command.Blueprint = GetSelectedBlueprint();
	Command.RotationTicks = (State.QuarterTurns * 6 + RotationOffset) % 24;
	Command.Depth = static_cast<uint8>(FMath::Clamp(DepthSteps + 5, 0, 14));
	Command.Candidate = IsSnappingEnabled() ? CandidateIndex : MIN_int32;
	return true;
}

void UNGBuildComponent::RequestPlace(bool bRepeat)
{
	if (!State.bActive) return;
	if (bDemolishMode)
	{
		if (!bRepeat) RequestDemolish();
		return;
	}
	const UNGBuildDefinition* Blueprint = GetSelectedBlueprint();
	if (!Blueprint || (bRepeat && (!bHolding || bPendingPlacement))) return;
	if (!bRepeat) EndPlacement();
	UpdatePreview();
	if (!bValidPlacement || !PreviewCommand.Blueprint || PreviewCommand.bRepeat != bRepeat) return;
	bHolding = bSnap && Blueprint->CanToggleSnap();
	bPendingPlacement = true;
	PreviewCommand.Sequence = ++PlacementSequence;
	ServerSubmit(PreviewCommand);
}

void UNGBuildComponent::EndPlacement()
{
	++PlacementSequence;
	bHolding = false;
	bPendingPlacement = false;
	FastAnchor.Reset();
}

void UNGBuildComponent::RequestDemolish()
{
	FNGBuildCommand Command;
	if (!CaptureView(Command)) return;
	const FNGBuildView View{Command.Origin, Command.Direction};
	FHitResult Hit;
	if (!FNGBuildPlacement::TraceView(*CastChecked<APawn>(GetOwner()), Hit, &View)) return;
	Command.Anchor = Cast<ANGBuiltStructure>(Hit.GetActor());
	if (!Command.Anchor) return;
	Command.bDemolish = true;
	ServerSubmit(Command);
}

void UNGBuildComponent::ServerSubmit_Implementation(const FNGBuildCommand& Command)
{
	const auto* Pawn = CastChecked<ANextgenoneCharacter>(GetOwner());
	auto* ASC = Cast<UNGAbilitySystemComponent>(Pawn->GetAbilitySystemComponent());
	const int32 PreviousCount = Placements.Num();
	const auto Previous = PreviousCount ? Placements.Last() : TWeakObjectPtr<ANGBuiltStructure>();
	if (ASC && ASC->GetAvatarActor() == Pawn && State.bActive && Command.Blueprint == State.Blueprint
		&& !Command.Origin.ContainsNaN() && !Command.Direction.ContainsNaN() && Command.Direction.IsNormalized()
		&& !Command.ExpectedLocation.ContainsNaN() && !Command.ExpectedRotation.ContainsNaN() && Command.ExpectedRotation.IsNormalized()
		&& FVector::DistSquared(Command.Origin, Pawn->GetPawnViewLocation()) <= FMath::Square(1200.)
		&& (Command.Candidate == MIN_int32 || (Command.Candidate >= 0 && Command.Candidate < 16))
		&& Command.Depth <= 14 && Command.RotationTicks < 24
		&& (!Command.bRepeat || (State.Blueprint && State.Blueprint->CanToggleSnap() && Command.Candidate != MIN_int32
			&& Previous.IsValid() && Previous.Get() == Command.Anchor && !Command.bDemolish)))
	{
		TGuardValue<const FNGBuildCommand*> Scope(ExecutingCommand, &Command);
		static const FGameplayTag DemolishTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Build.Demolish"));
		ASC->TryActivateAbilityByInputTag(Command.bDemolish ? DemolishTag : TAG_NGBuildInputPlace);
	}
	if (!Command.bDemolish)
		ClientPlacementResult(Command.Sequence, !Placements.IsEmpty() && Placements.Last() != Previous ? Placements.Last().Get() : nullptr);
}

void UNGBuildComponent::ClientPlacementResult_Implementation(uint32 Sequence, ANGBuiltStructure* Structure)
{
	if (Sequence != PlacementSequence) return;
	bPendingPlacement = false;
	if (Structure && bHolding) FastAnchor = Structure;
	else if (!FastAnchor.IsValid()) EndPlacement();
}

void UNGBuildComponent::ResetBrush()
{
	EndPlacement();
	CandidateTarget.Reset();
	SnapAnchor = {};
	CandidateIndex = CandidateCount = DepthSteps = 0;
	bHasSmoothedPreview = false;
	bHasLastSnap = false;
	PreviewCommand = {};
}

bool UNGBuildComponent::CanAffordBlueprint(const UNGBuildDefinition* Blueprint) const
{
	if (!Blueprint) return false;
	if (Blueprint->BuildCost.IsEmpty()) return true;
	const UNGInventoryManagerComponent* Inv = Inventory.Get();
	if (!Inv) return false;
	for (const FNGBuildCostEntry& Entry : Blueprint->BuildCost)
	{
		if (!Entry.ItemClass || Entry.Count <= 0) continue;
		if (Inv->GetTotalItemCountByDefinition(Entry.ItemClass) < Entry.Count) return false;
	}
	return true;
}

bool UNGBuildComponent::ConsumeBlueprintCost(const UNGBuildDefinition& Blueprint)
{
	if (Blueprint.BuildCost.IsEmpty()) return true;
	if (!CanAffordBlueprint(&Blueprint)) return false;
	UNGInventoryManagerComponent* Inv = Inventory.Get();
	if (!Inv) return false;

	TArray<FNGBuildCostEntry> Consumed;
	for (const FNGBuildCostEntry& Entry : Blueprint.BuildCost)
	{
		if (!Entry.ItemClass || Entry.Count <= 0) continue;
		if (!Inv->ConsumeItemsByDefinition(Entry.ItemClass, Entry.Count))
		{
			for (const FNGBuildCostEntry& Rollback : Consumed)
			{
				Inv->AddItemDefinition(Rollback.ItemClass, Rollback.Count);
			}
			return false;
		}
		Consumed.Add(Entry);
	}
	return true;
}

void UNGBuildComponent::RefundBlueprintCost(const UNGBuildDefinition& Blueprint, float Ratio, const FVector& DropOrigin)
{
	if (Ratio <= 0.f || Blueprint.BuildCost.IsEmpty()) return;
	UNGInventoryManagerComponent* Inv = Inventory.Get();
	UWorld* World = GetWorld();
	for (const FNGBuildCostEntry& Entry : Blueprint.BuildCost)
	{
		if (!Entry.ItemClass || Entry.Count <= 0) continue;
		const int32 RefundCount = FMath::FloorToInt(Entry.Count * Ratio);
		if (RefundCount <= 0) continue;
		if (Inv && Inv->CanAddItemDefinition(Entry.ItemClass, RefundCount))
		{
			Inv->AddItemDefinition(Entry.ItemClass, RefundCount);
		}
		else if (World)
		{
			FTransform SpawnTransform(FRotator::ZeroRotator, DropOrigin + FVector(0.f, 0.f, 30.f));
			if (auto* Pickup = World->SpawnActorDeferred<ANGItemPickup>(ANGItemPickup::StaticClass(), SpawnTransform,
				nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
			{
				Pickup->ItemClass = Entry.ItemClass;
				Pickup->StackCount = RefundCount;
				Pickup->FinishSpawning(SpawnTransform);
				Pickup->PublishDrop();
			}
		}
	}
}

bool UNGBuildComponent::Place()
{
	const UNGBuildDefinition* Blueprint = State.Blueprint;
	if (!Blueprint || !CanAffordBlueprint(Blueprint)
		|| !GetAvailableBlueprints().ContainsByPredicate([Blueprint](const UNGBuildDefinition* Entry) { return Entry == Blueprint; }))
		return false;
	auto& Pawn = *CastChecked<APawn>(GetOwner());
	FNGBuildPlacement Placement;
	if (ExecutingCommand)
	{
		const auto& Command = *ExecutingCommand;
		const FNGBuildView View{Command.Origin, Command.Direction};
		Placement = Command.bRepeat
			? NGFastBuilding::Find(Pawn, *Blueprint, Command.Anchor, View)
			: FNGBuildPlacement::Find(Pawn, *Blueprint, Command.RotationTicks, Command.Candidate, &View, Command.Depth);
		if (!Placement.Transform.GetLocation().Equals(Command.ExpectedLocation, 2.)
			|| !Placement.Transform.GetRotation().Equals(Command.ExpectedRotation, .002)) return false;
	}
	else Placement = FNGBuildPlacement::Find(Pawn, *Blueprint, State.QuarterTurns * 6);
	ANGBuiltStructure* Parent = ExecutingCommand && ExecutingCommand->bRepeat ? ExecutingCommand->Anchor.Get() : Placement.Target.Get();
	if (!Placement.bCanPlace || ANGBuiltStructure::PredictSupport(*Blueprint, Placement.Transform, Parent) <= 0.f) return false;
	if (!ConsumeBlueprintCost(*Blueprint)) return false;
	auto* Structure = GetWorld()->SpawnActorDeferred<ANGBuiltStructure>(ANGBuiltStructure::StaticClass(),
		Placement.Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Structure)
	{
		RefundBlueprintCost(*Blueprint, 1.f, Pawn.GetActorLocation());
		return false;
	}
	Structure->Initialize(*Blueprint, *Pawn.GetPlayerState());
	Structure->FinishSpawning(Placement.Transform);
	Structure->AttachSupports(Parent);
	if (Placements.Num() >= 32) Placements.RemoveAt(0);
	Placements.Add(Structure);
	if (PlacementMontage && !PlacementMontage->HasRootMotion()) MulticastPlayPlacement();
	return true;
}

bool UNGBuildComponent::Demolish()
{
	const auto& Pawn = *CastChecked<APawn>(GetOwner());
	FHitResult Hit;
	if (ExecutingCommand)
	{
		const FNGBuildView View{ExecutingCommand->Origin, ExecutingCommand->Direction};
		if (!FNGBuildPlacement::TraceView(Pawn, Hit, &View) || Hit.GetActor() != ExecutingCommand->Anchor) return false;
	}
	else if (!FNGBuildPlacement::TraceView(Pawn, Hit)) return false;
	auto* Structure = Cast<ANGBuiltStructure>(Hit.GetActor());
	TArray<FNGCollapsedBlock> Collapsed;
	if (!Structure || !Structure->Dismantle(Pawn.GetPlayerState(), &Collapsed)) return false;
	for (const FNGCollapsedBlock& Block : Collapsed)
	{
		if (Block.Definition) RefundBlueprintCost(*Block.Definition, Block.Definition->RefundRatio, Block.Location);
	}
	return true;
}

bool UNGBuildComponent::Undo()
{
	const auto& Pawn = *CastChecked<APawn>(GetOwner());
	while (!Placements.IsEmpty())
	{
		if (auto* Structure = Placements.Last().Get())
		{
			TArray<FNGCollapsedBlock> Collapsed;
			if (!Structure->Dismantle(Pawn.GetPlayerState(), &Collapsed)) return false;
			Placements.Pop();
			for (const FNGCollapsedBlock& Block : Collapsed)
			{
				if (Block.Definition) RefundBlueprintCost(*Block.Definition, 1.f, Block.Location);
			}
			return true;
		}
		Placements.Pop();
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

void UNGBuildComponent::SetDemolishMode(bool bEnabled)
{
	const bool bNewMode = State.bActive && bEnabled;
	if (bDemolishMode == bNewMode) return;
	bDemolishMode = bNewMode;
	EndPlacement();
	if (bDemolishMode)
	{
		ClearPreview();
		UpdateDemolishPreview();
	}
	else
	{
		ClearDemolishTarget();
		if (State.bActive && CastChecked<APawn>(GetOwner())->IsLocallyControlled()) UpdatePreview();
	}
	OnBuildStateChanged.Broadcast();
}

void UNGBuildComponent::ToggleDemolishMode()
{
	if (!State.bActive) return;
	SetDemolishMode(!bDemolishMode);
}

void UNGBuildComponent::ClearDemolishTarget()
{
	if (auto* Prev = DemolishTarget.Get())
	{
		Prev->SetDemolishHighlight(false, nullptr);
	}
	DemolishTarget.Reset();
}

void UNGBuildComponent::UpdateDemolishPreview()
{
	const auto& Pawn = *CastChecked<APawn>(GetOwner());
	FHitResult Hit;
	ANGBuiltStructure* NextTarget = nullptr;
	if (State.bActive && bDemolishMode && FNGBuildPlacement::TraceView(Pawn, Hit))
	{
		NextTarget = Cast<ANGBuiltStructure>(Hit.GetActor());
	}
	if (DemolishTarget.Get() != NextTarget)
	{
		ClearDemolishTarget();
		DemolishTarget = NextTarget;
		if (NextTarget)
		{
			NextTarget->SetDemolishHighlight(true, InvalidPreviewMaterial.Get());
		}
	}
}

void UNGBuildComponent::OnRep_State()
{
	const bool bLocal = CastChecked<APawn>(GetOwner())->IsLocallyControlled();
	PrimaryComponentTick.TickInterval = bLocal ? 0.f : 0.1f;
	SetComponentTickEnabled(State.bActive && (bLocal || GetOwner()->HasAuthority()));
	if (!State.bActive || !bLocal)
	{
		PendingBlueprint.Reset();
		bDemolishMode = false;
		ClearDemolishTarget();
		ClearPreview();
		RotationOffset = 0;
		RefreshMappingContext();
	}
	else
	{
		if (PendingBlueprint.Get() == State.Blueprint.Get()) PendingBlueprint.Reset();
		const bool bWasSubscribed = InputSubsystem.IsValid();
		RefreshMappingContext();
		const UNGBuildDefinition* ActiveBlueprint = GetSelectedBlueprint();
		if (PreviewDefinition.Get() != ActiveBlueprint)
		{
			ResetBrush();
			if (bWasSubscribed && ActiveBlueprint && !PendingBlueprint.IsValid())
			{
				const auto* PC = Cast<APlayerController>(CastChecked<APawn>(GetOwner())->GetController());
				if (PC) NGBuildPreferences::Remember(PC->GetLocalPlayer(), TEXT("Block"), ActiveBlueprint->GetPathName());
			}
		}
	}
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
	if (!Desired) return;
	const FString LastBlock = NGBuildPreferences::Read(Player, TEXT("Block"));
	const UNGBuildDefinition* Current = GetSelectedBlueprint();
	if (LastBlock.IsEmpty() || (Current && Current->GetPathName() == LastBlock)) return;
	for (const UNGBuildDefinition* Entry : GetAvailableBlueprints())
	{
		if (Entry->GetPathName() == LastBlock)
		{
			ChooseBlueprint(Entry);
			break;
		}
	}
}

void UNGBuildComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (GetOwner()->HasAuthority() && State.bActive && !CanKeepMode()) { ResetMode(); return; }
	if (CastChecked<APawn>(GetOwner())->IsLocallyControlled())
	{
		if (bDemolishMode) UpdateDemolishPreview();
		else UpdatePreview(DeltaTime);
	}
	else
	{
		ClearDemolishTarget();
		ClearPreview();
	}
}

void UNGBuildComponent::UpdatePreview(float DeltaTime)
{
	const auto* Blueprint = GetSelectedBlueprint();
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

	const auto& Pawn = *CastChecked<APawn>(GetOwner());
	const FTransform LastSnapTransform(PreviewCommand.ExpectedRotation, PreviewCommand.ExpectedLocation);
	PreviewCommand = {};
	bValidPlacement = false;
	if (!CaptureView(PreviewCommand)) return;
	const FNGBuildView View{PreviewCommand.Origin, PreviewCommand.Direction, SnapAnchor.bLocked ? &SnapAnchor : nullptr};
	PreviewCommand.bRepeat = bHolding && FastAnchor.IsValid();
	PreviewCommand.Anchor = FastAnchor.Get();
	const bool bUseSnap = IsSnappingEnabled();
	const FTransform* Preferred = (!PreviewCommand.bRepeat && bUseSnap && CandidateIndex == 0 && bHasLastSnap)
		? &LastSnapTransform : nullptr;
	auto Placement = PreviewCommand.bRepeat
		? NGFastBuilding::Find(Pawn, *Blueprint, FastAnchor.Get(), View)
		: FNGBuildPlacement::Find(Pawn, *Blueprint, PreviewCommand.RotationTicks, PreviewCommand.Candidate, &View, PreviewCommand.Depth, Preferred, true);
	if (!PreviewCommand.bRepeat && bUseSnap && CandidateIndex && (CandidateTarget != Placement.Target || CandidateIndex >= Placement.CandidateCount))
	{
		CandidateIndex = PreviewCommand.Candidate = 0;
		Preferred = bHasLastSnap ? &LastSnapTransform : nullptr;
		Placement = FNGBuildPlacement::Find(Pawn, *Blueprint, PreviewCommand.RotationTicks, 0, &View, PreviewCommand.Depth, Preferred, true);
	}
	CandidateTarget = Placement.Target;
	CandidateCount = Placement.CandidateCount;
	if (SnapAnchor.Holds(Placement.AimPoint) && !PreviewCommand.bRepeat)
	{
		if (!Placement.bSnapped || Placement.Target != SnapAnchor.Target)
		{
			Placement.bHasTarget = Placement.bCanPlace = false;
		}
	}
	else if (!PreviewCommand.bRepeat && Placement.bSnapped && Placement.bCanPlace)
	{
		SnapAnchor = {Placement.Target, Placement.SnapPoint, Placement.SnapNormal, Placement.AimPoint, false};
	}
	else SnapAnchor = {};
	if (!PreviewCommand.bRepeat && bUseSnap && Placement.bSnapped)
	{
		PreviewCommand.Candidate = Placement.CandidateIndex;
	}
	PreviewCommand.ExpectedLocation = Placement.Transform.GetLocation();
	PreviewCommand.ExpectedRotation = Placement.Transform.GetRotation();
	const auto* Parent = PreviewCommand.bRepeat ? FastAnchor.Get() : Placement.Target.Get();
	const float MaxLoad = FMath::Max(Blueprint->BlockMaxHorizontalLoad, Blueprint->BlockMaxVerticalLoad);
	Stability = Placement.bCanPlace && MaxLoad > 0.f
		? ANGBuiltStructure::PredictSupport(*Blueprint, Placement.Transform, Parent) / MaxLoad : 0.f;
	bValidPlacement = Stability > 0.f && CanAffordBlueprint(Blueprint);
	PreviewRoot->SetVisibility(Placement.bHasTarget && (bValidPlacement || InvalidPreviewMaterial), true);
	if (!Placement.bHasTarget)
	{
		bHasSmoothedPreview = false;
		bHasLastSnap = false;
		for (UStaticMeshComponent* Leg : PreviewLegMeshes) if (Leg) Leg->SetVisibility(false);
		return;
	}
	if (Placement.bSnapped && Placement.bCanPlace)
	{
		bHasLastSnap = true;
	}
	else if (!Placement.bSnapped)
	{
		bHasLastSnap = false;
	}

	// Live Coding can replace the registered variable while the preview is active.
	const IConsoleVariable* Speed = IConsoleManager::Get().FindConsoleVariable(PreviewSpeedName);
	const float InterpSpeed = Speed ? Speed->GetFloat() : DefaultPreviewInterpSpeed;
	SmoothedPreviewTransform = Placement.PreviewPose(SmoothedPreviewTransform, bHasSmoothedPreview, InterpSpeed, DeltaTime);
	bHasSmoothedPreview = true;
	PreviewRoot->SetWorldTransform(SmoothedPreviewTransform);
	UMaterialInterface* Material = bValidPlacement ? ValidPreviewMaterial.Get() : InvalidPreviewMaterial.Get();
	for (UStaticMeshComponent* Mesh : PreviewMeshes)
		if (Mesh->GetOverlayMaterial() != Material) Mesh->SetOverlayMaterial(Material);

	// Update live Subnautica support leg preview
	int32 ActiveLegs = 0;
	if (Blueprint->bGenerateSupportLegs && GetWorld())
	{
		if (UStaticMesh* LegMesh = Blueprint->SupportLegMesh.LoadSynchronous())
		{
			const FBox LegBox = LegMesh->GetBoundingBox();
			TArray<FNGSupportLeg> Legs;
			FNGBuildPlacement::ComputeSupportLegs(*GetWorld(), *Blueprint, SmoothedPreviewTransform, nullptr, Legs);
			ActiveLegs = Legs.Num();
			for (int32 i = 0; i < ActiveLegs; ++i)
			{
				if (i >= PreviewLegMeshes.Num())
				{
					auto* LegComp = NewObject<UStaticMeshComponent>(GetOwner());
					LegComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					LegComp->SetGenerateOverlapEvents(false);
					LegComp->SetCastShadow(false);
					LegComp->SetCanEverAffectNavigation(false);
					LegComp->RegisterComponent();
					PreviewLegMeshes.Add(LegComp);
				}
				UStaticMeshComponent* LegComp = PreviewLegMeshes[i];
				if (LegComp->GetStaticMesh() != LegMesh) LegComp->SetStaticMesh(LegMesh);
				LegComp->SetWorldTransform(Legs[i].GetMeshTransform(LegBox));
				LegComp->SetVisibility(true);
				if (LegComp->GetOverlayMaterial() != Material) LegComp->SetOverlayMaterial(Material);
			}
		}
	}
	for (int32 i = ActiveLegs; i < PreviewLegMeshes.Num(); ++i)
	{
		if (PreviewLegMeshes[i]) PreviewLegMeshes[i]->SetVisibility(false);
	}
}

void UNGBuildComponent::ClearPreview()
{
	ResetBrush();
	for (UStaticMeshComponent* Mesh : PreviewMeshes) Mesh->DestroyComponent();
	PreviewMeshes.Reset();
	for (UStaticMeshComponent* Mesh : PreviewLegMeshes) Mesh->DestroyComponent();
	PreviewLegMeshes.Reset();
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
