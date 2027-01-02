#include "Gameplay/Building/NGBuiltStructure.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildPlacement.h"
#include "Gameplay/Character/NGRobotPowerComponent.h"
#include "Gameplay/Character/NextgenoneCharacter.h"
#include "Gameplay/Interaction/NGItemPickup.h"
#include "Gameplay/Space/NGPlanetNavComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"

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
	Health = FMath::Max(1.f, InDefinition.MaxHealth);
}

float ANGBuiltStructure::GetMaxHealth() const
{
	return Definition ? FMath::Max(1.f, Definition->MaxHealth) : 100.f;
}

float ANGBuiltStructure::GetHealthPercent() const
{
	return FMath::Clamp(Health / GetMaxHealth(), 0.f, 1.f);
}

void ANGBuiltStructure::SetDemolishHighlight(bool bEnabled, UMaterialInterface* OverlayMaterial)
{
	UMaterialInterface* Desired = bEnabled ? OverlayMaterial : nullptr;
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->GetOverlayMaterial() != Desired)
		{
			Mesh->SetOverlayMaterial(Desired);
		}
	}
}

bool ANGBuiltStructure::WasBuiltBy(const APlayerState* Builder) const
{
	return Builder && BuilderState.Get() == Builder;
}

void ANGBuiltStructure::BeginPlay()
{
	Super::BeginPlay();
	RebuildMeshes();
	if (HasAuthority() && Definition && Definition->PowerChargeRadius > 0.f && Definition->PowerChargeRatePerSecond > 0.f)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(PowerChargeTimer, this, &ANGBuiltStructure::PulsePowerCharge, 0.5f, true);
		}
	}
}

void ANGBuiltStructure::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PowerChargeTimer);
	}
	UpdatePlanetNavObstacle(false);
	Super::EndPlay(EndPlayReason);
}

void ANGBuiltStructure::PulsePowerCharge()
{
	if (!HasAuthority() || !Definition || Definition->PowerChargeRadius <= 0.f || Definition->PowerChargeRatePerSecond <= 0.f) return;
	UWorld* World = GetWorld();
	if (!World) return;

	const FVector Origin = GetActorLocation();
	const double RadiusSq = FMath::Square(static_cast<double>(Definition->PowerChargeRadius));
	const float ChargeStep = Definition->PowerChargeRatePerSecond * 0.5f;
	for (TActorIterator<ANextgenoneCharacter> It(World); It; ++It)
	{
		ANextgenoneCharacter* Char = *It;
		if (!IsValid(Char) || Char->IsDead()) continue;
		if (FVector::DistSquared(Origin, Char->GetActorLocation()) > RadiusSq) continue;
		if (UNGRobotPowerComponent* Power = Char->RobotPower)
		{
			Power->NotifyExternalCharge(ChargeStep);
		}
	}
}

void ANGBuiltStructure::UpdatePlanetNavObstacle(bool bRegister)
{
	UWorld* World = GetWorld();
	auto* Subsystem = World ? World->GetSubsystem<UNGPlanetNavSubsystem>() : nullptr;
	if (bRegisteredNavObstacle)
	{
		if (UNGPlanetNavComponent* OldNav = Subsystem ? Subsystem->FindNavForLocation(NavObstacleCenter) : nullptr)
		{
			OldNav->MarkObstacleSphere(NavObstacleCenter, NavObstacleRadius, false);
		}
		bRegisteredNavObstacle = false;
	}
	if (!bRegister || !HasAuthority() || !Definition || !Subsystem) return;

	const FBox LocalBounds = Definition->GetBounds();
	if (!LocalBounds.IsValid) return;
	const FVector WorldCenter = GetActorTransform().TransformPosition(LocalBounds.GetCenter());
	const float WorldRadius = static_cast<float>(LocalBounds.GetExtent().Size() * GetActorScale3D().GetAbsMax());
	if (WorldRadius <= 10.f) return;

	if (UNGPlanetNavComponent* Nav = Subsystem->FindNavForLocation(WorldCenter))
	{
		Nav->MarkObstacleSphere(WorldCenter, WorldRadius, true);
		NavObstacleCenter = WorldCenter;
		NavObstacleRadius = WorldRadius;
		bRegisteredNavObstacle = true;
	}
}

void ANGBuiltStructure::RebuildMeshes()
{
	if (!Meshes.IsEmpty() || !Definition || !Definition->IsUsable()) return;

	for (int32 PartIndex = 0; PartIndex < Definition->Parts.Num(); ++PartIndex)
	{
		const FNGBuildPart& Part = Definition->Parts[PartIndex];
		auto* StaticMesh = Part.ResolveMesh();
		if (!StaticMesh) continue;
		auto* Mesh = NewObject<UStaticMeshComponent>(this, FName(TEXT("BuildPart"), PartIndex + 1));
		Mesh->SetNetAddressable();
		Mesh->SetStaticMesh(StaticMesh);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetRelativeTransform(Part.Transform);
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}

	if (Definition->bGenerateSupportLegs && GetWorld())
	{
		if (UStaticMesh* LegMesh = Definition->SupportLegMesh.LoadSynchronous())
		{
			const FBox LegBox = LegMesh->GetBoundingBox();
			TArray<FNGSupportLeg> Legs;
			FNGBuildPlacement::ComputeSupportLegs(*GetWorld(), *Definition, GetActorTransform(), this, Legs);
			for (const FNGSupportLeg& Leg : Legs)
			{
				const FVector Offset = GetActorTransform().InverseTransformPosition(Leg.TopWorld) - Definition->GetBounds().GetCenter();
				const int32 Corner = (Offset.X > 0. ? 1 : 0) | (Offset.Y > 0. ? 2 : 0);
				auto* LegComp = NewObject<UStaticMeshComponent>(this, FName(TEXT("SupportLeg"), Corner + 1));
				LegComp->SetNetAddressable();
				LegComp->SetStaticMesh(LegMesh);
				LegComp->SetupAttachment(GetRootComponent());
				LegComp->SetWorldTransform(Leg.GetMeshTransform(LegBox));
				LegComp->SetCollisionProfileName(TEXT("BlockAll"));
				LegComp->SetGenerateOverlapEvents(false);
				LegComp->RegisterComponent();
				Meshes.Add(LegComp);
			}
		}
	}
	UpdatePlanetNavObstacle(true);
}

void ANGBuiltStructure::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ANGBuiltStructure, Stability);
	DOREPLIFETIME(ANGBuiltStructure, Health);
	DOREPLIFETIME_CONDITION(ANGBuiltStructure, Definition, COND_InitialOnly);
}

namespace
{
	float PassLoad(const UNGBuildDefinition& Block, const FTransform& Pose, const ANGBuiltStructure& Parent, float Load)
	{
		const auto* Source = Parent.GetDefinition();
		if (!Source || Load <= 0.f) return 0.f;
		const FVector Direction = (Pose.TransformPosition(Block.GetBounds().GetCenter())
			- Parent.GetActorTransform().TransformPosition(Source->GetBounds().GetCenter())).GetSafeNormal();
		const float Limit = FMath::Abs(Direction.Dot(Pose.GetUnitAxis(EAxis::Z))) > .707
			? Block.BlockMaxVerticalLoad : Block.BlockMaxHorizontalLoad;
		const float SourceLimit = FMath::Abs(Direction.Dot(Parent.GetActorUpVector())) > .707
			? Source->BlockMaxVerticalLoad : Source->BlockMaxHorizontalLoad;
		return FMath::Max(0.f, FMath::Min3(Load, Limit, SourceLimit) - Block.BlockWeight);
	}
}

float ANGBuiltStructure::PredictSupport(const UNGBuildDefinition& Block, const FTransform& Transform, const ANGBuiltStructure* Parent)
{
	if (!Parent || FNGBuildPlacement::IsGrounded(*Parent->GetWorld(), Block, Transform))
		return FMath::Max(Block.BlockMaxHorizontalLoad, Block.BlockMaxVerticalLoad);
	return PassLoad(Block, Transform, *Parent, Parent->Stability);
}

void ANGBuiltStructure::AttachSupports(ANGBuiltStructure* Parent)
{
	check(HasAuthority() && Definition);
	bGrounded = !Parent || FNGBuildPlacement::IsGrounded(*GetWorld(), *Definition, GetActorTransform());
	Stability = bGrounded ? FMath::Max(Definition->BlockMaxHorizontalLoad, Definition->BlockMaxVerticalLoad) : 0.f;
	auto Link = [this](ANGBuiltStructure* Neighbor)
	{
		if (!IsValid(Neighbor) || Neighbor == this || !Neighbor->Definition) return;
		Links.AddUnique(Neighbor);
		Neighbor->Links.AddUnique(this);
		Stability = FMath::Max(Stability, PassLoad(*Definition, GetActorTransform(), *Neighbor, Neighbor->Stability));
	};
	Link(Parent);
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
		const FTransform Pose = Mesh->GetComponentTransform();
		TArray<FOverlapResult> Nearby;
		GetWorld()->OverlapMultiByObjectType(Nearby, Pose.TransformPosition(Box.GetCenter()), Pose.GetRotation(),
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(Box.GetExtent() * Pose.GetScale3D() + FVector(1.5)),
			FCollisionQueryParams(SCENE_QUERY_STAT(BuildSupports), false, this));
		for (const FOverlapResult& Overlap : Nearby) Link(Cast<ANGBuiltStructure>(Overlap.GetActor()));
	}
	TArray<ANGBuiltStructure*> Queue{this};
	for (int32 Index = 0; Index < Queue.Num(); ++Index)
	{
		auto* Node = Queue[Index];
		for (const auto& Edge : Node->Links)
		{
			auto* Other = Edge.Get();
			if (!Other || Other->bGrounded) continue;
			const float Transfer = PassLoad(*Other->Definition, Other->GetActorTransform(), *Node, Node->Stability);
			if (Transfer <= Other->Stability) continue;
			Other->Stability = Transfer;
			Other->ForceNetUpdate();
			Queue.Add(Other);
		}
	}
}

void ANGBuiltStructure::SpawnSalvageDrop(UWorld& World, const UNGBuildDefinition& Block, const FVector& Location, float Ratio)
{
	if (Ratio <= 0.f || Block.BuildCost.IsEmpty()) return;
	for (const FNGBuildCostEntry& Entry : Block.BuildCost)
	{
		if (!Entry.ItemClass || Entry.Count <= 0) continue;
		const int32 DropCount = FMath::FloorToInt(Entry.Count * Ratio);
		if (DropCount <= 0) continue;
		const FVector Offset(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-35.f, 35.f), 25.f);
		FTransform SpawnTransform(FRotator::ZeroRotator, Location + Offset);
		if (auto* Pickup = World.SpawnActorDeferred<ANGItemPickup>(ANGItemPickup::StaticClass(), SpawnTransform,
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
		{
			Pickup->ItemClass = Entry.ItemClass;
			Pickup->StackCount = DropCount;
			Pickup->FinishSpawning(SpawnTransform);
			Pickup->PublishDrop();
		}
	}
}

bool ANGBuiltStructure::CollapseAndDestroy(APlayerState* RestrictBuilder, TArray<FNGCollapsedBlock>* OutCollapsed, bool bSpawnSalvageDrops)
{
	if (!HasAuthority()) return false;
	if (RestrictBuilder && !WasBuiltBy(RestrictBuilder)) return false;

	TMap<ANGBuiltStructure*, float> Loads;
	TArray<ANGBuiltStructure*> Connected{this};
	TArray<ANGBuiltStructure*> Queue;
	for (int32 Index = 0; Index < Connected.Num(); ++Index)
	{
		for (const auto& Edge : Connected[Index]->Links)
		{
			auto* Other = Edge.Get();
			if (!Other || Other == this || Loads.Contains(Other)) continue;
			Connected.Add(Other);
			Loads.Add(Other, Other->bGrounded ? Other->Stability : 0.f);
			if (Other->bGrounded) Queue.Add(Other);
		}
	}
	for (int32 Index = 0; Index < Queue.Num(); ++Index)
	{
		auto* Node = Queue[Index];
		for (const auto& Edge : Node->Links)
		{
			auto* Other = Edge.Get();
			if (!Other || Other == this || Other->bGrounded) continue;
			const float Transfer = PassLoad(*Other->Definition, Other->GetActorTransform(), *Node, Loads[Node]);
			if (Transfer <= Loads[Other]) continue;
			Loads[Other] = Transfer;
			Queue.Add(Other);
		}
	}
	if (RestrictBuilder)
	{
		for (const auto& Entry : Loads)
			if (Entry.Value <= 0.f && !Entry.Key->WasBuiltBy(RestrictBuilder)) return false;
	}

	UWorld* World = GetWorld();
	const UNGBuildDefinition* SelfDef = Definition;
	const FVector SelfLoc = GetActorLocation();

	if (!Destroy()) return false;

	if (OutCollapsed && SelfDef)
	{
		OutCollapsed->Add(FNGCollapsedBlock{SelfDef, SelfLoc});
	}
	if (bSpawnSalvageDrops && World && SelfDef)
	{
		SpawnSalvageDrop(*World, *SelfDef, SelfLoc, SelfDef->RefundRatio * 0.5f);
	}

	for (const auto& Entry : Loads)
	{
		if (Entry.Value <= 0.f)
		{
			if (const UNGBuildDefinition* OtherDef = Entry.Key->Definition)
			{
				const FVector OtherLoc = Entry.Key->GetActorLocation();
				if (OutCollapsed) OutCollapsed->Add(FNGCollapsedBlock{OtherDef, OtherLoc});
				if (bSpawnSalvageDrops && World) SpawnSalvageDrop(*World, *OtherDef, OtherLoc, OtherDef->RefundRatio * 0.5f);
			}
			Entry.Key->Destroy();
			continue;
		}
		Entry.Key->Links.RemoveAll([&Loads](const auto& Edge)
		{
			return !Edge.IsValid() || Loads.FindRef(Edge.Get()) <= 0.f;
		});
		Entry.Key->Stability = Entry.Value;
		Entry.Key->ForceNetUpdate();
	}
	return true;
}

bool ANGBuiltStructure::Dismantle(APlayerState* Builder, TArray<FNGCollapsedBlock>* OutCollapsed)
{
	return CollapseAndDestroy(Builder, OutCollapsed, false);
}

float ANGBuiltStructure::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f || Health <= 0.f) return 0.f;
	const float Applied = FMath::Min(Health, DamageAmount);
	Health = FMath::Max(0.f, Health - Applied);
	ForceNetUpdate();
	if (Health <= 0.f)
	{
		CollapseAndDestroy(nullptr, nullptr, true);
	}
	return Applied;
}
