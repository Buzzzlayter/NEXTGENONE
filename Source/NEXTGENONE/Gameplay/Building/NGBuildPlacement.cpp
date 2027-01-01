#include "Gameplay/Building/NGBuildPlacement.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildSurface.h"
#include "Gameplay/Building/NGBuildSnapGeometry.h"
#include "Gameplay/Building/NGBuildSnapSelection.h"
#include "Gameplay/Building/NGBuiltStructure.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarBuildDebugSnap(
		TEXT("ng.Build.DebugSnap"),
		0,
		TEXT("Debug draw building snap polyhedra and candidates: 0=off, 1=hulls+candidates, 2=+IsClear boxes"),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarBuildSnapHysteresis(
		TEXT("ng.Build.SnapHysteresis"),
		22.f,
		TEXT("Score hysteresis margin for keeping the previously snapped candidate to prevent jitter"),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarBuildMaxTerrainEmbed(
		TEXT("ng.Build.MaxTerrainEmbed"),
		0.60f,
		TEXT("Fraction of block height (0..0.85) allowed to embed/sink into uneven asteroid terrain"),
		ECVF_Default);

	constexpr double BuildReach = 900.;
	constexpr double MaxDynamicBuildReach = 2600.;
	constexpr double SurfaceClearance = 0.75;
	constexpr double EdgeSnapRange = 55.;
	constexpr double PortSnapRange = 260.;

	const TCHAR* LexToString(ENGBuildPortKind Kind)
	{
		switch (Kind)
		{
		case ENGBuildPortKind::Corridor: return TEXT("Corridor");
		case ENGBuildPortKind::FloorEdge: return TEXT("FloorEdge");
		case ENGBuildPortKind::WallSlot: return TEXT("WallSlot");
		case ENGBuildPortKind::DoorSlot: return TEXT("DoorSlot");
		case ENGBuildPortKind::Vertical: return TEXT("Vertical");
		default: return TEXT("Any");
		}
	}

	void DrawDebugPorts(const UWorld& World, const TArray<FNGBuildPort>& Ports, const FTransform& OwnerTransform, const FString& Prefix)
	{
		for (const FNGBuildPort& Port : Ports)
		{
			const FTransform WorldPort = Port.GetLocalTransform() * OwnerTransform;
			const FVector Pos = WorldPort.GetLocation();
			const FVector Fwd = WorldPort.GetUnitAxis(EAxis::X);
			const FVector UpVec = WorldPort.GetUnitAxis(EAxis::Z);
			const FColor Color = Port.bIsAttachmentSlot ? FColor::Orange : FColor::Cyan;
			DrawDebugSphere(&World, Pos, 7.f, 8, Color, false, 0.f, SDPG_Foreground, 1.5f);
			DrawDebugDirectionalArrow(&World, Pos, Pos + Fwd * 35., 10.f, Color, false, 0.f, SDPG_Foreground, 1.5f);
			DrawDebugDirectionalArrow(&World, Pos, Pos + UpVec * 20., 6.f, FColor::White, false, 0.f, SDPG_Foreground, 1.f);
			const FString Label = FString::Printf(TEXT("%s:%s (%s)"), *Prefix, *Port.Name.ToString(), LexToString(Port.Kind));
			DrawDebugString(&World, Pos + UpVec * 22., Label, nullptr, Color, 0.f, true, 0.9f);
		}
	}

	void DrawDebugLegs(const UWorld& World, const TArray<FNGSupportLeg>& Legs)
	{
		for (const FNGSupportLeg& Leg : Legs)
		{
			DrawDebugLine(&World, Leg.TopWorld, Leg.BottomWorld, FColor(80, 180, 255), false, 0.f, SDPG_Foreground, 2.5f);
			DrawDebugSphere(&World, Leg.BottomWorld, 6.f, 8, FColor::Green, false, 0.f, SDPG_Foreground, 1.5f);
		}
	}

	double GetSupportDistance(const FBox& Bounds, const FQuat& Rotation, const FVector& Normal)
	{
		return FVector::DotProduct(Bounds.GetExtent(), Rotation.UnrotateVector(Normal).GetAbs());
	}

	FQuat GetBuildRotation(const FVector& GravityUp, const ANGBuiltStructure* SnapTarget, uint8 RotationTicks)
	{
		const double Angle = (RotationTicks % 24) * (UE_DOUBLE_PI / 12.);
		const FVector Up = SnapTarget ? SnapTarget->GetActorUpVector() : GravityUp;
		const FQuat GravityFrame = FQuat::FindBetweenNormals(FVector::UpVector, Up);
		FQuat Base = GravityFrame;
		if (SnapTarget)
		{
			const FQuat TargetRotation = SnapTarget->GetActorQuat();
			const FVector LocalForward = TargetRotation.UnrotateVector(GravityFrame.GetForwardVector());
			const double LocalYaw = FMath::Atan2(LocalForward.Y, LocalForward.X);
			const int32 AlignmentTurns = FMath::RoundToInt(LocalYaw / UE_DOUBLE_HALF_PI);
			Base = TargetRotation * FQuat(FVector::UpVector, AlignmentTurns * UE_DOUBLE_HALF_PI);
		}
		return Base * FQuat(FVector::UpVector, Angle);
	}

	NGBuildSnap::FHull BuildDefinitionHull(const UNGBuildDefinition& Definition, const FTransform& Transform)
	{
		if (Definition.Parts.Num() == 1)
		{
			const FNGBuildPart& Part = Definition.Parts[0];
			if (const UStaticMesh* Mesh = Part.ResolveMesh())
			{
				return NGBuildSnap::FHull::ForMesh(*Mesh).Transformed(Part.Transform * Transform);
			}
		}
		const FBox Bounds = Definition.GetBounds();
		const TArray<FVector> Corners{
			{Bounds.Min.X, Bounds.Min.Y, Bounds.Min.Z}, {Bounds.Max.X, Bounds.Min.Y, Bounds.Min.Z},
			{Bounds.Max.X, Bounds.Max.Y, Bounds.Min.Z}, {Bounds.Min.X, Bounds.Max.Y, Bounds.Min.Z},
			{Bounds.Min.X, Bounds.Min.Y, Bounds.Max.Z}, {Bounds.Max.X, Bounds.Min.Y, Bounds.Max.Z},
			{Bounds.Max.X, Bounds.Max.Y, Bounds.Max.Z}, {Bounds.Min.X, Bounds.Max.Y, Bounds.Max.Z}};
		return NGBuildSnap::FHull::FromPoints(Corners).Transformed(Transform);
	}

	struct FSnapCandidate
	{
		FTransform Transform;
		TWeakObjectPtr<ANGBuiltStructure> Target;
		FVector Point = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		double Score = 0.;
	};

	bool RankSnapCandidates(const FSnapCandidate& A, const FSnapCandidate& B)
	{
		return NGBuildSnap::RankBefore(A, B, [](const FSnapCandidate& First, const FSnapCandidate& Second)
		{
			// Coincident ports can belong to different supports. Avoid process-local actor IDs.
			if (First.Target == Second.Target) return false;
			const auto* Left = First.Target.Get();
			const auto* Right = Second.Target.Get();
			if (!Left || !Right) return Left != nullptr;
			return NGBuildSnap::GeometryKey(Left->GetActorTransform()) < NGBuildSnap::GeometryKey(Right->GetActorTransform());
		});
	}

	bool HasExplicitSnapSockets(const UNGBuildDefinition& Definition)
	{
		for (const FNGBuildPart& Part : Definition.Parts)
		{
			if (const UStaticMesh* Mesh = Part.ResolveMesh())
			{
				for (const UStaticMeshSocket* Socket : Mesh->Sockets)
				{
					if (Socket && (Socket->Tag.StartsWith(TEXT("Snap_")) || Socket->SocketName.ToString().StartsWith(TEXT("Snap_"))))
					{
						return true;
					}
				}
			}
		}
		return false;
	}

	void AddSnapFaces(const UStaticMeshComponent& Mesh, ANGBuiltStructure& Structure, const FHitResult& Hit,
		const FBox& MovingBounds, const FVector& Up, uint8 RotationTicks, TArray<FSnapCandidate>& Candidates)
	{
		const UStaticMesh* StaticMesh = Mesh.GetStaticMesh();
		if (!StaticMesh) return;
		const FTransform Frame = Structure.GetActorTransform();
		const FBox Target = StaticMesh->GetBoundingBox().TransformBy(Mesh.GetComponentTransform().GetRelativeTransform(Frame));
		const FQuat Rotation = GetBuildRotation(Up, &Structure, RotationTicks);
		const FQuat RelativeRotation = Frame.GetRotation().Inverse() * Rotation;
		const FVector Point = Frame.InverseTransformPosition(Hit.ImpactPoint);
		const FVector LocalNormal = Frame.InverseTransformVectorNoScale(Hit.ImpactNormal);
		const FVector Normal = LocalNormal.GetAbs();
		const bool bDirectHit = Hit.GetComponent() == &Mesh;
		const int32 HitAxis = Normal.X >= Normal.Y && Normal.X >= Normal.Z ? 0 : (Normal.Y >= Normal.Z ? 1 : 2);
		const FVector TargetCenter = Target.GetCenter();

		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (!bDirectHit && Axis == 2) continue;
			const bool bHitFace = bDirectHit && Axis == HitAxis;
			const double Side = (bHitFace ? LocalNormal[Axis] : Point[Axis] - TargetCenter[Axis]) >= 0. ? 1. : -1.;
			const double Edge = Side > 0. ? Target.Max[Axis] : Target.Min[Axis];
			const double Distance = FMath::Abs(Point[Axis] - Edge);
			const double Range = bDirectHit ? FMath::Min(EdgeSnapRange, Target.GetExtent()[Axis] * .45) : EdgeSnapRange;
			if (!bHitFace && Distance > Range) continue;
			if (!bDirectHit && (Side * (Point[Axis] - Edge) < -SurfaceClearance
				|| FVector::DistSquared(Point, Target.GetClosestPointTo(Point)) > FMath::Square(EdgeSnapRange))) continue;

			FVector FaceNormal = FVector::ZeroVector;
			FaceNormal[Axis] = Side;
			FVector Center = TargetCenter;
			Center[Axis] = Edge + Side * (GetSupportDistance(MovingBounds, RelativeRotation, FaceNormal) + SurfaceClearance);
			if (Axis != 2)
			{
				const double MovingHeight = GetSupportDistance(MovingBounds, RelativeRotation, FVector::UpVector);
				const bool bAlignTop = bDirectHit && Point.Z > TargetCenter.Z;
				Center.Z = bAlignTop ? Target.Max.Z - MovingHeight : Target.Min.Z + MovingHeight;
			}
			const FTransform Transform(Rotation, Frame.TransformPosition(Center) - Rotation.RotateVector(MovingBounds.GetCenter()));
			const double BeyondCorner = !bDirectHit ? FMath::Abs(Point[1 - Axis] - Target.GetClosestPointTo(Point)[1 - Axis]) : 0.;
			FVector LocalSnapPoint = TargetCenter;
			LocalSnapPoint[Axis] = Edge;
			const double BaseScore = bHitFace ? EdgeSnapRange + 1. : Distance + 2. * BeyondCorner;
			const FVector WorldSnapPoint = Frame.TransformPosition(LocalSnapPoint);
			const FVector WorldSnapNormal = Frame.TransformVectorNoScale(FaceNormal).GetSafeNormal();
			Candidates.Add({
				Transform,
				&Structure,
				WorldSnapPoint,
				WorldSnapNormal,
				BaseScore
			});
			if (Axis != 2 && bDirectHit && FMath::Abs(Point.Z - TargetCenter.Z) < Target.GetExtent().Z * 0.35)
			{
				const double MovingHeight = GetSupportDistance(MovingBounds, RelativeRotation, FVector::UpVector);
				const bool bAlignTop = Point.Z > TargetCenter.Z;
				FVector AltCenter = Center;
				AltCenter.Z = bAlignTop ? Target.Min.Z + MovingHeight : Target.Max.Z - MovingHeight;
				if (!FMath::IsNearlyEqual(AltCenter.Z, Center.Z, 1.0))
				{
					const FTransform AltTransform(Rotation, Frame.TransformPosition(AltCenter) - Rotation.RotateVector(MovingBounds.GetCenter()));
					Candidates.Add({
						AltTransform,
						&Structure,
						WorldSnapPoint,
						WorldSnapNormal,
						BaseScore + 10.
					});
				}
			}
		}
	}

	void DrawDebugClearBoxes(const UWorld& World, const UNGBuildDefinition& Definition, const FTransform& Transform, bool bClear)
	{
		const FColor BoxColor = bClear ? FColor(60, 220, 120) : FColor(255, 60, 60);
		for (const FNGBuildPart& Part : Definition.Parts)
		{
			const UStaticMesh* Mesh = Part.ResolveMesh();
			if (!Mesh) continue;
			const FTransform PartWorld = Part.Transform * Transform;
			const FBox Bounds = Mesh->GetBoundingBox();
			const FVector Extent = Bounds.GetExtent() * PartWorld.GetScale3D().GetAbs();
			const FVector Margin = (Extent * 0.15).ComponentMin(FVector(2.5)).ComponentMax(FVector(SurfaceClearance));
			const FVector InsetExtent = (Extent - Margin).ComponentMax(FVector(0.1));
			DrawDebugBox(&World, PartWorld.TransformPosition(Bounds.GetCenter()), InsetExtent,
				PartWorld.GetRotation(), BoxColor, false, 0.f, SDPG_Foreground, 1.2f);
		}
	}
}

double FNGBuildPlacement::GetReachForDefinition(const UNGBuildDefinition* Definition)
{
	if (!Definition) return BuildReach;
	const FBox Bounds = Definition->GetBounds();
	if (!Bounds.IsValid) return BuildReach;
	const double Radius = Bounds.GetExtent().Size();
	return FMath::Clamp(BuildReach + Radius * static_cast<double>(Definition->PlacementReachMultiplier), BuildReach, MaxDynamicBuildReach);
}

int32 FNGBuildPlacement::ComputeSupportLegs(const UWorld& World, const UNGBuildDefinition& Definition, const FTransform& Transform,
	const AActor* IgnoreActor, TArray<FNGSupportLeg>& OutLegs)
{
	OutLegs.Reset();
	if (!Definition.bGenerateSupportLegs || Definition.MaxSupportLegLength <= 10.f) return 0;
	const FBox Bounds = Definition.GetBounds();
	if (!Bounds.IsValid) return 0;

	const FVector Extent = Bounds.GetExtent();
	const double DesiredInset = FMath::Max(1., static_cast<double>(Definition.SupportLegInset));
	const double InsetX = FMath::Min(DesiredInset, Extent.X * 0.45);
	const double InsetY = FMath::Min(DesiredInset, Extent.Y * 0.45);
	const double MinX = Bounds.Min.X + InsetX;
	const double MaxX = Bounds.Max.X - InsetX;
	const double MinY = Bounds.Min.Y + InsetY;
	const double MaxY = Bounds.Max.Y - InsetY;
	const double BottomZ = Bounds.Min.Z + 8.0;

	const FVector LocalAnchors[4] = {
		{MinX, MinY, BottomZ},
		{MaxX, MinY, BottomZ},
		{MaxX, MaxY, BottomZ},
		{MinX, MaxY, BottomZ}
	};

	const FVector UpAxis = Transform.GetUnitAxis(EAxis::Z).GetSafeNormal();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildSupportLegs), false);
	if (IgnoreActor) Query.AddIgnoredActor(IgnoreActor);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);

	const double MaxLen = static_cast<double>(Definition.MaxSupportLegLength);
	for (const FVector& LocalAnchor : LocalAnchors)
	{
		const FVector Start = Transform.TransformPosition(LocalAnchor);
		const FVector End = Start - UpAxis * MaxLen;
		FHitResult Hit;
		if (World.LineTraceSingleByObjectType(Hit, Start, End, Objects, Query))
		{
			if (Cast<ANGBuiltStructure>(Hit.GetActor())) continue;
			const double Length = FVector::Dist(Start, Hit.ImpactPoint);
			if (Length >= 4.0)
			{
				OutLegs.Add({Start, Hit.ImpactPoint, Transform.GetRotation(), FVector2D(InsetX, InsetY), Length});
			}
		}
	}
	return OutLegs.Num();
}

bool FNGBuildPlacement::IsClear(const APawn& Pawn, const UNGBuildDefinition& Definition, const FTransform& Transform,
	const AActor* IgnoreActor)
{
	UWorld* World = Pawn.GetWorld();
	if (!World) return false;

	FCollisionObjectQueryParams Objects;
	for (const ECollisionChannel Channel : {ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody})
		Objects.AddObjectTypesToQuery(Channel);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildOverlap), false);
	if (IgnoreActor) Query.AddIgnoredActor(IgnoreActor);

	const bool bModularInset = Definition.PlacementMode == ENGBuildPlacementMode::GridModule
		|| Definition.PlacementMode == ENGBuildPlacementMode::SlotAttachment;
	const double TerrainEmbedFrac = FMath::Clamp(static_cast<double>(CVarBuildMaxTerrainEmbed.GetValueOnGameThread()), 0., 0.85);
	const FBox PanelBounds = Definition.IsFloorPanel() && Definition.Parts.Num() > 1
		? Definition.GetBounds() : FBox(ForceInit);

	for (const FNGBuildPart& Part : Definition.Parts)
	{
		const auto* Mesh = Part.ResolveMesh();
		if (!Mesh) return false;
		const FTransform PartWorld = Part.Transform * Transform;
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Scale = PartWorld.GetScale3D().GetAbs();
		const FVector Extent = Bounds.GetExtent() * Scale;
		const double MaxInset = bModularInset ? 8.0 : 2.5;
		const FVector Margin = (Extent * 0.15).ComponentMin(FVector(MaxInset)).ComponentMax(FVector(SurfaceClearance));
		const FVector InsetExtent = (Extent - Margin).ComponentMax(FVector(0.1));

		// 1. Check overlaps with other structures, pawns, physics bodies, and dynamic objects (never allowed)
		TArray<FOverlapResult> Overlaps;
		bool bHitTerrain = false;
		if (World->OverlapMultiByObjectType(Overlaps, PartWorld.TransformPosition(Bounds.GetCenter()),
			PartWorld.GetRotation(), Objects, FCollisionShape::MakeBox(InsetExtent), Query))
		{
			for (const FOverlapResult& Overlap : Overlaps)
			{
				const UPrimitiveComponent* Comp = Overlap.GetComponent();
				const AActor* Actor = Overlap.GetActor();
				if (!Comp) continue;
				const ECollisionChannel ObjType = Comp->GetCollisionObjectType();
				const bool bIsTerrain = ObjType == ECC_WorldStatic && !Cast<ANGBuiltStructure>(Actor);
				if (bIsTerrain)
				{
					bHitTerrain = true;
					continue;
				}
				return false;
			}
		}

		// 2. Allow lower portion of block to embed/sink into uneven asteroid terrain,
		//    but still reject if the upper clearance zone is buried inside solid rock.
		if (bHitTerrain)
		{
			if (TerrainEmbedFrac <= 0.01) return false;
			const double LocalHeight = Bounds.GetSize().Z;
			double UpperMinZ = Bounds.Min.Z + LocalHeight * TerrainEmbedFrac;
			if (PanelBounds.IsValid && Part.Transform.GetUnitAxis(EAxis::Z).Z > .9999)
			{
				const double Cutoff = PanelBounds.Min.Z + PanelBounds.GetSize().Z * TerrainEmbedFrac;
				UpperMinZ = FMath::Max(Bounds.Min.Z, (Cutoff - Part.Transform.GetLocation().Z) / Scale.Z);
			}
			const double UpperMaxZ = Bounds.Max.Z - (Margin.Z / FMath::Max(Scale.Z, 0.01));
			if (UpperMaxZ > UpperMinZ + 1.0)
			{
				const FVector UpperLocalCenter(Bounds.GetCenter().X, Bounds.GetCenter().Y, (UpperMinZ + UpperMaxZ) * 0.5);
				const FVector UpperExtent(
					InsetExtent.X,
					InsetExtent.Y,
					FMath::Max(0.1, (UpperMaxZ - UpperMinZ) * 0.5 * Scale.Z));
				TArray<FOverlapResult> UpperOverlaps;
				if (World->OverlapMultiByObjectType(UpperOverlaps, PartWorld.TransformPosition(UpperLocalCenter),
					PartWorld.GetRotation(), FCollisionObjectQueryParams(ECC_WorldStatic),
					FCollisionShape::MakeBox(UpperExtent), Query))
				{
					for (const FOverlapResult& Overlap : UpperOverlaps)
					{
						if (!Cast<ANGBuiltStructure>(Overlap.GetActor()))
						{
							return false;
						}
					}
				}
			}
		}
	}
	return true;
}

bool FNGBuildPlacement::IsGrounded(UWorld& World, const UNGBuildDefinition& Definition, const FTransform& Transform)
{
	if (Definition.bGenerateSupportLegs && Definition.bAllowFloatingWithLegs)
	{
		TArray<FNGSupportLeg> Legs;
		if (ComputeSupportLegs(World, Definition, Transform, nullptr, Legs) > 0)
		{
			return true;
		}
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildGround), false);
	for (const FNGBuildPart& Part : Definition.Parts)
	{
		const auto* Mesh = Part.ResolveMesh();
		if (!Mesh) continue;
		const FTransform PartWorld = Part.Transform * Transform;
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Extent = Bounds.GetExtent() * PartWorld.GetScale3D().GetAbs() + FVector(SurfaceClearance + 2.0);
		TArray<FOverlapResult> Overlaps;
		if (World.OverlapMultiByObjectType(Overlaps, PartWorld.TransformPosition(Bounds.GetCenter()),
			PartWorld.GetRotation(), Objects, FCollisionShape::MakeBox(Extent), Query))
		{
			for (const FOverlapResult& Overlap : Overlaps)
			{
				if (!Cast<ANGBuiltStructure>(Overlap.GetActor()))
				{
					return true;
				}
			}
		}
	}
	return false;
}

void FNGBuildPlacement::GetNeighbors(const ANGBuiltStructure& Anchor, TArray<FTransform>& OutNeighbors)
{
	OutNeighbors.Reset();
	const UNGBuildDefinition* Def = Anchor.GetDefinition();
	if (!Def || !Def->CanToggleSnap() || !Def->IsUsable()) return;

	const FTransform BaseTransform = Anchor.GetActorTransform();
	if (Def->PlacementMode == ENGBuildPlacementMode::GridModule)
	{
		TArray<FNGBuildPort> Ports;
		Def->GetEffectivePorts(Ports);
		const FTransform FlipZ(FQuat(FVector::UpVector, UE_DOUBLE_PI));
		for (const FNGBuildPort& FixedPort : Ports)
		{
			if (FixedPort.bIsAttachmentSlot) continue;
			if (Def->IsFloorPanel() && FixedPort.Kind != ENGBuildPortKind::FloorEdge) continue;
			const FTransform FixedWorld = FixedPort.GetLocalTransform() * BaseTransform;
			const FTransform TargetFrame = FlipZ * FixedWorld;
			for (const FNGBuildPort& MovingPort : Ports)
			{
				if (MovingPort.bIsAttachmentSlot || !UNGBuildDefinition::ArePortsCompatible(FixedPort.Kind, MovingPort.Kind)) continue;
				const FTransform Candidate = MovingPort.GetLocalTransform().Inverse() * TargetFrame;
				if (!Candidate.GetLocation().Equals(BaseTransform.GetLocation(), 5.0))
				{
					OutNeighbors.Add(Candidate);
				}
			}
		}
		return;
	}

	const NGBuildSnap::FHull Hull = BuildDefinitionHull(*Def, BaseTransform);
	TArray<NGBuildSnap::FCandidate> Pairs;
	NGBuildSnap::GetPairs(Hull, Hull, nullptr, Pairs);
	for (const NGBuildSnap::FCandidate& Pair : Pairs)
	{
		FTransform Next = BaseTransform;
		Next.AddToTranslation(Pair.Offset);
		OutNeighbors.Add(Next);
	}
}

bool FNGBuildPlacement::TraceView(const APawn& Pawn, FHitResult& Hit, const FNGBuildView* View, double MaxReach)
{
	FVector Start = FVector::ZeroVector;
	FVector Dir = FVector::ForwardVector;
	if (View)
	{
		Start = View->Origin;
		Dir = View->Direction.GetSafeNormal();
	}
	else
	{
		const AController* Controller = Pawn.GetController();
		if (!Controller) return false;
		FRotator Rot;
		Controller->GetPlayerViewPoint(Start, Rot);
		Dir = Rot.Vector();
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildTarget), true, &Pawn);
	TArray<AActor*> Attached;
	Pawn.GetAttachedActors(Attached, true, true);
	Query.AddIgnoredActors(Attached);
	if (!Pawn.GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Dir * (MaxReach + 500.),
		ECC_Visibility, Query) || FVector::DistSquared(Hit.ImpactPoint, Pawn.GetActorLocation()) > FMath::Square(MaxReach))
		return false;

	if (!Pawn.HasAuthority()) return true;
	FHitResult Occlusion;
	const FVector Eyes = Pawn.GetPawnViewLocation();
	return !Pawn.GetWorld()->LineTraceSingleByChannel(Occlusion, Eyes, Hit.ImpactPoint, ECC_Visibility, Query)
		|| (Occlusion.GetComponent() == Hit.GetComponent() && FVector::DistSquared(Occlusion.ImpactPoint, Hit.ImpactPoint) <= 100.);
}

FNGBuildPlacement FNGBuildPlacement::Find(const APawn& Pawn, const UNGBuildDefinition& Definition, uint8 RotationTicks,
	int32 Candidate, const FNGBuildView* View, uint8 Depth, const FTransform* PreferredTransform, bool bDrawDebug)
{
	FNGBuildPlacement Result;
	FHitResult Hit;
	const double DynamicReach = GetReachForDefinition(&Definition);
	if (!Definition.IsUsable() || !TraceView(Pawn, Hit, View, DynamicReach)) return Result;
	Result.AimPoint = Hit.ImpactPoint;
	UPrimitiveComponent* Surface = Hit.GetComponent();
	auto* Structure = Cast<ANGBuiltStructure>(Hit.GetActor());
	if (!Surface) return Result;
	const ECollisionChannel SurfaceType = Surface->GetCollisionObjectType();
	const bool bWorldSupport = SurfaceType == ECC_WorldStatic
		|| (SurfaceType == ECC_WorldDynamic && Surface->GetComponentVelocity().IsNearlyZero());
	if (!Structure && (!bWorldSupport || Surface->IsSimulatingPhysics(Hit.BoneName))) return Result;

	const int32 DebugLevel = (bDrawDebug && Pawn.GetWorld() && Pawn.GetWorld()->GetNetMode() != NM_DedicatedServer)
		? CVarBuildDebugSnap.GetValueOnGameThread() : 0;
	if (DebugLevel > 0)
	{
		DrawDebugSphere(Pawn.GetWorld(), Hit.ImpactPoint, 4.f, 8, FColor::Magenta, false, 0.f, SDPG_Foreground, 1.f);
		DrawDebugDirectionalArrow(Pawn.GetWorld(), Hit.ImpactPoint, Hit.ImpactPoint + Hit.ImpactNormal * 30.,
			8.f, FColor::Magenta, false, 0.f, SDPG_Foreground, 1.2f);
	}

	const auto* Character = Cast<ACharacter>(&Pawn);
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	const FVector Up = Movement ? -Movement->GetGravityDirection() : Pawn.GetActorUpVector();
	const FBox Bounds = Definition.GetBounds();
	if (!Bounds.IsValid) return Result;

	const int32 SignedDepth = static_cast<int32>(Depth) - 5;
	const bool bAssembly = NGBuildSurface::IsLargeAssembly(Definition, &Bounds);
	const double DepthOffset = -SignedDepth * (bAssembly ? 10. : 0.1 * Bounds.GetSize().Z);
	const bool bSnapEnabled = Definition.UsesSnap(Candidate != MIN_int32);

	// --- Subnautica-style SurfaceProp (interior/platform decor, free surface placement) ---
	if (Definition.PlacementMode == ENGBuildPlacementMode::SurfaceProp)
	{
		const FVector AlignUp = Definition.bAlignPropToSurfaceNormal
			? Hit.ImpactNormal.GetSafeNormal()
			: (Structure ? Structure->GetActorUpVector() : Up);
		const FQuat Rotation = GetBuildRotation(AlignUp, Structure, RotationTicks);
		const FVector Normal = Hit.ImpactNormal;
		const FVector Center = Hit.ImpactPoint + Normal * (GetSupportDistance(Bounds, Rotation, Normal) + SurfaceClearance + DepthOffset);
		Result.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.GetCenter()));
		Result.Target = Structure;
		Result.SnapPoint = Hit.ImpactPoint;
		Result.SnapNormal = Normal;
		Result.bHasTarget = true;
		Result.bCanPlace = IsClear(Pawn, Definition, Result.Transform);
		if (DebugLevel >= 2)
		{
			DrawDebugClearBoxes(*Pawn.GetWorld(), Definition, Result.Transform, Result.bCanPlace);
		}
		return Result;
	}

	// --- Subnautica-style GridModule & SlotAttachment (direct typed ports, no convex hull) ---
	if (Definition.PlacementMode == ENGBuildPlacementMode::GridModule
		|| Definition.PlacementMode == ENGBuildPlacementMode::SlotAttachment)
	{
		const bool bIsAttachment = Definition.PlacementMode == ENGBuildPlacementMode::SlotAttachment;
		TArray<FNGBuildPort> MovingPorts;
		Definition.GetEffectivePorts(MovingPorts);

		TArray<ANGBuiltStructure*> NearbyStructures;
		if (Structure) NearbyStructures.Add(Structure);
		{
			TArray<FOverlapResult> Nearby;
			Pawn.GetWorld()->OverlapMultiByObjectType(Nearby, Hit.ImpactPoint, FQuat::Identity,
				FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(PortSnapRange));
			for (const FOverlapResult& Overlap : Nearby)
			{
				if (auto* Neighbor = Cast<ANGBuiltStructure>(Overlap.GetActor()))
				{
					NearbyStructures.AddUnique(Neighbor);
				}
			}
		}

		if (bSnapEnabled)
		{
			TArray<FSnapCandidate> Candidates;
			const FTransform FlipZ(FQuat(FVector::UpVector, UE_DOUBLE_PI));
			const int32 QuarterTurns = (RotationTicks / 6) % 4;
			const FTransform VerticalSpin(FQuat(FVector::UpVector, QuarterTurns * UE_DOUBLE_HALF_PI));
			const FQuat DesiredRotation = GetBuildRotation(Up, Structure, RotationTicks);

			for (ANGBuiltStructure* TargetStruct : NearbyStructures)
			{
				const UNGBuildDefinition* TargetDef = TargetStruct ? TargetStruct->GetDefinition() : nullptr;
				if (!TargetDef || !TargetDef->IsUsable()) continue;
				TArray<FNGBuildPort> FixedPorts;
				TargetDef->GetEffectivePorts(FixedPorts);
				if (FixedPorts.IsEmpty()) continue;
				const bool bJoinFloors = Definition.IsFloorPanel() && TargetDef->IsFloorPanel();
				const double TargetTop = bJoinFloors ? TargetDef->GetBounds().Max.Z : 0.;

				const FTransform TargetActorTransform = TargetStruct->GetActorTransform();
				if (DebugLevel > 0 && TargetStruct == Structure)
				{
					DrawDebugPorts(*Pawn.GetWorld(), FixedPorts, TargetActorTransform, TEXT("T"));
				}

				for (const FNGBuildPort& FixedPort : FixedPorts)
				{
					if (FixedPort.bIsAttachmentSlot != bIsAttachment) continue;
					if (bJoinFloors && FixedPort.Kind != ENGBuildPortKind::FloorEdge) continue;
					FTransform FixedLocal = FixedPort.GetLocalTransform();
					if (bJoinFloors) FixedLocal.AddToTranslation(FVector::UpVector * (TargetTop - FixedPort.Location.Z));
					const FTransform FixedWorld = FixedLocal * TargetActorTransform;
					const double DistToAim = FVector::Dist(Hit.ImpactPoint, FixedWorld.GetLocation());
					if (DistToAim > PortSnapRange && TargetStruct != Structure) continue;

					if (bIsAttachment)
					{
						if (!UNGBuildDefinition::ArePortsCompatible(FixedPort.Kind, Definition.AttachmentSlotKind)) continue;

						// Reject slot if another built structure already occupies it
						bool bOccupied = false;
						for (ANGBuiltStructure* Other : NearbyStructures)
						{
							if (!Other || Other == TargetStruct) continue;
							if (FVector::DistSquared(Other->GetActorLocation(), FixedWorld.GetLocation()) < FMath::Square(25.))
							{
								bOccupied = true;
								break;
							}
						}
						if (bOccupied) continue;

						bool bMatchedMovingPort = false;
						for (const FNGBuildPort& MovingPort : MovingPorts)
						{
							if (!MovingPort.bIsAttachmentSlot) continue;
							bMatchedMovingPort = true;
							const FTransform FinalTransform = MovingPort.GetLocalTransform().Inverse() * FixedWorld;
							Candidates.Add({
								FinalTransform,
								TargetStruct,
								FixedWorld.GetLocation(),
								FixedWorld.GetUnitAxis(EAxis::X),
								DistToAim
							});
						}
						if (!bMatchedMovingPort)
						{
							Candidates.Add({
								FixedWorld,
								TargetStruct,
								FixedWorld.GetLocation(),
								FixedWorld.GetUnitAxis(EAxis::X),
								DistToAim
							});
						}
					}
					else
					{
						const FTransform TargetFrame = FixedPort.Kind == ENGBuildPortKind::Vertical
							? (VerticalSpin * FixedWorld)
							: (FlipZ * FixedWorld);
						for (const FNGBuildPort& MovingPort : MovingPorts)
						{
							if (MovingPort.bIsAttachmentSlot) continue;
							if (bJoinFloors && MovingPort.Kind != ENGBuildPortKind::FloorEdge) continue;
							if (!UNGBuildDefinition::ArePortsCompatible(FixedPort.Kind, MovingPort.Kind)) continue;

							FTransform MovingLocal = MovingPort.GetLocalTransform();
							if (bJoinFloors) MovingLocal.AddToTranslation(FVector::UpVector * (Bounds.Max.Z - MovingPort.Location.Z));
							const FTransform FinalTransform = MovingLocal.Inverse() * TargetFrame;
							const double AngularDiff = DesiredRotation.AngularDistance(FinalTransform.GetRotation());
							const double Score = DistToAim + AngularDiff * 35.0;
							Candidates.Add({
								FinalTransform,
								TargetStruct,
								FixedWorld.GetLocation(),
								FixedWorld.GetUnitAxis(EAxis::X),
								Score
							});
						}
					}
				}
			}

			Candidates.StableSort(RankSnapCandidates);

			TArray<FSnapCandidate> UniqueCandidates;
			UniqueCandidates.Reserve(FMath::Min(Candidates.Num(), 32));
			for (const FSnapCandidate& Entry : Candidates)
			{
				const bool bDuplicate = UniqueCandidates.ContainsByPredicate([&Entry](const FSnapCandidate& Existing)
				{
					return Existing.Transform.GetLocation().Equals(Entry.Transform.GetLocation(), 2.0)
						&& Existing.Transform.GetRotation().Equals(Entry.Transform.GetRotation(), 0.01);
				});
				if (!bDuplicate)
				{
					UniqueCandidates.Add(Entry);
					if (UniqueCandidates.Num() >= 32) break;
				}
			}

			TArray<FSnapCandidate> ValidCandidates;
			for (const FSnapCandidate& Entry : UniqueCandidates)
			{
				const AActor* ClearIgnore = bIsAttachment ? Entry.Target.Get() : nullptr;
				if (!IsClear(Pawn, Definition, Entry.Transform, ClearIgnore)) continue;
				if (ANGBuiltStructure::PredictSupport(Definition, Entry.Transform, Entry.Target.Get()) > 0.f)
				{
					ValidCandidates.Add(Entry);
					if (ValidCandidates.Num() >= 16) break;
				}
			}

			const TArray<FSnapCandidate>& Pool = !ValidCandidates.IsEmpty() ? ValidCandidates : UniqueCandidates;
			if (!Pool.IsEmpty())
			{
				const int32 PoolCount = FMath::Min(Pool.Num(), 16);
				int32 Index = FMath::Clamp(Candidate, 0, PoolCount - 1);
				if (Candidate == 0 && PreferredTransform && PoolCount > 1)
				{
					const double Hysteresis = FMath::Max(0., static_cast<double>(CVarBuildSnapHysteresis.GetValueOnGameThread()));
					const double MaxScore = Pool[0].Score + Hysteresis;
					for (int32 i = 0; i < PoolCount; ++i)
					{
						if (Pool[i].Score > MaxScore) continue;
						if (Pool[i].Transform.GetLocation().Equals(PreferredTransform->GetLocation(), 2.0)
							&& Pool[i].Transform.GetRotation().Equals(PreferredTransform->GetRotation(), 0.01))
						{
							Index = i;
							break;
						}
					}
				}
				if (View && View->LockedAnchor && View->LockedAnchor->Holds(Result.AimPoint))
				{
					const int32 Match = View->LockedAnchor->FindMatch(Pool, PoolCount);
					if (Match == INDEX_NONE)
					{
						Result.CandidateCount = PoolCount;
						return Result;
					}
					Index = Match;
				}
				if (View && View->ExpectedSnap)
				{
					Index = NGBuildSnap::FindExpected(ValidCandidates, Candidate, *View->ExpectedSnap);
					if (Index == INDEX_NONE) return Result;
				}
				const FSnapCandidate& Picked = Pool[Index];
				Result.Transform = Picked.Transform;
				Result.Target = Picked.Target;
				Result.SnapPoint = Picked.Point;
				Result.SnapNormal = Picked.Normal;
				Result.CandidateIndex = Index;
				Result.CandidateCount = PoolCount;
				Result.bHasTarget = true;
				Result.bSnapped = true;
				Result.bCanPlace = !ValidCandidates.IsEmpty();

				if (DebugLevel > 0)
				{
					const UWorld& World = *Pawn.GetWorld();
					DrawDebugPorts(World, MovingPorts, Result.Transform, TEXT("M"));
					if (Definition.bGenerateSupportLegs)
					{
						TArray<FNGSupportLeg> Legs;
						ComputeSupportLegs(World, Definition, Result.Transform, nullptr, Legs);
						DrawDebugLegs(World, Legs);
					}
					if (DebugLevel >= 2)
					{
						DrawDebugClearBoxes(World, Definition, Result.Transform, Result.bCanPlace);
					}
				}
				return Result;
			}
		}

		// SlotAttachment cannot be placed free-floating without a compatible slot
		if (bIsAttachment)
		{
			const FQuat Rotation = GetBuildRotation(Up, Structure, RotationTicks);
			const FVector Center = Hit.ImpactPoint + Hit.ImpactNormal * (GetSupportDistance(Bounds, Rotation, Hit.ImpactNormal) + SurfaceClearance);
			Result.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.GetCenter()));
			Result.Target = Structure;
			Result.SnapPoint = Hit.ImpactPoint;
			Result.SnapNormal = Hit.ImpactNormal;
			Result.bHasTarget = true;
			Result.bCanPlace = false;
			return Result;
		}

		// Free placement of GridModule on terrain (starts a new Subnautica base frame aligned to local gravity Up)
		// Auto-level across the 4 corners of the asteroid slope so it sits cleanly on legs without burying or floating.
		const FQuat Rotation = GetBuildRotation(Up, nullptr, RotationTicks);
		const double HalfHeight = GetSupportDistance(Bounds, Rotation, Up);
		double BaseElevation = 0.;
		if (Definition.bGenerateSupportLegs)
		{
			const FVector Ext = Bounds.GetExtent();
			const FVector LocalCorners[4] = {
				{Bounds.Min.X, Bounds.Min.Y, Bounds.Min.Z},
				{Bounds.Max.X, Bounds.Min.Y, Bounds.Min.Z},
				{Bounds.Max.X, Bounds.Max.Y, Bounds.Min.Z},
				{Bounds.Min.X, Bounds.Max.Y, Bounds.Min.Z}
			};
			FCollisionQueryParams LevelQuery(SCENE_QUERY_STAT(BuildAsteroidLevel), false, &Pawn);
			FCollisionObjectQueryParams GroundObjects;
			GroundObjects.AddObjectTypesToQuery(ECC_WorldStatic);
			double HighestCornerOffset = -DBL_MAX;
			int32 HitCount = 0;
			const FVector PivotCenter = Hit.ImpactPoint;
			for (const FVector& LocalCorner : LocalCorners)
			{
				const FVector CornerXY = PivotCenter + Rotation.RotateVector(FVector(LocalCorner.X - Bounds.GetCenter().X, LocalCorner.Y - Bounds.GetCenter().Y, 0.));
				FHitResult CornerHit;
				if (Pawn.GetWorld()->LineTraceSingleByObjectType(CornerHit, CornerXY + Up * 350., CornerXY - Up * 450., GroundObjects, LevelQuery))
				{
					if (!Cast<ANGBuiltStructure>(CornerHit.GetActor()))
					{
						const double DeltaUp = (CornerHit.ImpactPoint - PivotCenter) | Up;
						HighestCornerOffset = FMath::Max(HighestCornerOffset, DeltaUp);
						++HitCount;
					}
				}
			}
			// Sit slightly below the highest bump (embeds ~10% on high corner) while legs extend on the low corners
			const double SlopeOffset = HitCount > 0 ? FMath::Clamp(HighestCornerOffset * 0.5, -120., 180.) : 0.;
			BaseElevation = SlopeOffset + 25.0;
		}
		else
		{
			BaseElevation = SurfaceClearance;
		}
		const FVector Center = Hit.ImpactPoint + Up * (HalfHeight + BaseElevation + DepthOffset);
		Result.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.GetCenter()));
		Result.Target = nullptr;
		Result.SnapPoint = Hit.ImpactPoint;
		Result.SnapNormal = Up;
		Result.bHasTarget = true;
		if (!Structure && !Definition.bGenerateSupportLegs && Definition.Parts.Num() > 1)
		{
			if ((Hit.ImpactNormal | Up) < .5
				|| !NGBuildSurface::Settle(*Surface, Definition, Result.Transform, DynamicReach, SurfaceClearance))
				return Result;
			Result.Transform.AddToTranslation(Up * DepthOffset);
		}
		const bool bClear = IsClear(Pawn, Definition, Result.Transform);
		const bool bGrounded = IsGrounded(*Pawn.GetWorld(), Definition, Result.Transform);
		Result.bCanPlace = bClear && bGrounded;
		if (DebugLevel > 0)
		{
			const UWorld& World = *Pawn.GetWorld();
			DrawDebugPorts(World, MovingPorts, Result.Transform, TEXT("Free"));
			if (Definition.bGenerateSupportLegs)
			{
				TArray<FNGSupportLeg> Legs;
				ComputeSupportLegs(World, Definition, Result.Transform, nullptr, Legs);
				DrawDebugLegs(World, Legs);
			}
			if (DebugLevel >= 2)
			{
				DrawDebugClearBoxes(World, Definition, Result.Transform, Result.bCanPlace);
			}
		}
		return Result;
	}

	if (bSnapEnabled)
	{
		const auto* FixedMesh = Cast<UStaticMeshComponent>(Surface);
		const bool bMovingHasSockets = HasExplicitSnapSockets(Definition);
		TArray<FSnapCandidate> Candidates;
		TArray<ANGBuiltStructure*> SocketTargets;

		if (Structure && FixedMesh)
		{
			const UNGBuildDefinition* TargetDef = Structure->GetDefinition();
			if (bMovingHasSockets || (TargetDef && HasExplicitSnapSockets(*TargetDef)))
			{
				SocketTargets.Add(Structure);
			}
			else
			{
				AddSnapFaces(*FixedMesh, *Structure, Hit, Bounds, Up, RotationTicks, Candidates);
			}
		}
		else
		{
			TArray<FOverlapResult> Nearby;
			Pawn.GetWorld()->OverlapMultiByObjectType(Nearby, Hit.ImpactPoint, FQuat::Identity,
				FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(EdgeSnapRange));
			TSet<const UStaticMeshComponent*> Checked;
			for (const FOverlapResult& Overlap : Nearby)
			{
				auto* Neighbor = Cast<ANGBuiltStructure>(Overlap.GetActor());
				const auto* Mesh = Cast<UStaticMeshComponent>(Overlap.GetComponent());
				if (!Neighbor || !Mesh || Checked.Contains(Mesh)) continue;
				Checked.Add(Mesh);
				const UNGBuildDefinition* TargetDef = Neighbor->GetDefinition();
				if (bMovingHasSockets || (TargetDef && HasExplicitSnapSockets(*TargetDef)))
				{
					SocketTargets.AddUnique(Neighbor);
				}
				else
				{
					AddSnapFaces(*Mesh, *Neighbor, Hit, Bounds, Up, RotationTicks, Candidates);
				}
			}
		}

		if (!SocketTargets.IsEmpty())
		{
			FVector ViewDir = FVector::ForwardVector;
			if (View)
			{
				ViewDir = View->Direction.GetSafeNormal();
			}
			else if (const AController* PC = Pawn.GetController())
			{
				FVector Dummy;
				FRotator Rot;
				PC->GetPlayerViewPoint(Dummy, Rot);
				ViewDir = Rot.Vector();
			}

			for (ANGBuiltStructure* TargetStruct : SocketTargets)
			{
				const UNGBuildDefinition* TargetDef = TargetStruct ? TargetStruct->GetDefinition() : nullptr;
				if (!TargetDef || !TargetDef->IsUsable()) continue;
				const FQuat Rotation = GetBuildRotation(Up, TargetStruct, RotationTicks);
				const FVector BaseOrigin = Hit.ImpactPoint + Hit.ImpactNormal * (GetSupportDistance(Bounds, Rotation, Hit.ImpactNormal) + SurfaceClearance)
					- Rotation.RotateVector(Bounds.GetCenter());
				const FTransform BaseTransform(Rotation, BaseOrigin);
				const NGBuildSnap::FHull FixedHull = BuildDefinitionHull(*TargetDef, TargetStruct->GetActorTransform());
				const NGBuildSnap::FHull MovingHull = BuildDefinitionHull(Definition, BaseTransform);
				const NGBuildSnap::FAim Aim{Hit.ImpactPoint, Hit.ImpactNormal, ViewDir, Up, TargetStruct == Structure};

				TArray<NGBuildSnap::FCandidate> Pairs;
				NGBuildSnap::GetPairs(FixedHull, MovingHull, &Aim, Pairs);
				for (const NGBuildSnap::FCandidate& Pair : Pairs)
				{
					FTransform FinalTransform = BaseTransform;
					FinalTransform.AddToTranslation(Pair.Offset);
					Candidates.Add({FinalTransform, TargetStruct, Pair.Point, Pair.Normal, Pair.Score});
				}
			}
		}

		Candidates.StableSort(RankSnapCandidates);

		TArray<FSnapCandidate> UniqueCandidates;
		UniqueCandidates.Reserve(FMath::Min(Candidates.Num(), 32));
		for (const FSnapCandidate& Entry : Candidates)
		{
			const bool bDuplicate = UniqueCandidates.ContainsByPredicate([&Entry](const FSnapCandidate& Existing)
			{
				return Existing.Transform.GetLocation().Equals(Entry.Transform.GetLocation(), 1.0)
					&& Existing.Transform.GetRotation().Equals(Entry.Transform.GetRotation(), 0.01);
			});
			if (!bDuplicate)
			{
				UniqueCandidates.Add(Entry);
				if (UniqueCandidates.Num() >= 32) break;
			}
		}

		TArray<FSnapCandidate> SupportedCandidates;
		TArray<FSnapCandidate> ClearCandidates;
		for (const FSnapCandidate& Entry : UniqueCandidates)
		{
			if (!IsClear(Pawn, Definition, Entry.Transform)) continue;
			if (ANGBuiltStructure::PredictSupport(Definition, Entry.Transform, Entry.Target.Get()) > 0.f)
			{
				SupportedCandidates.Add(Entry);
				if (SupportedCandidates.Num() >= 16) break;
			}
			else if (ClearCandidates.Num() < 16)
			{
				ClearCandidates.Add(Entry);
			}
		}

		const TArray<FSnapCandidate>& ValidCandidates = !SupportedCandidates.IsEmpty() ? SupportedCandidates : ClearCandidates;
		const TArray<FSnapCandidate>& Pool = !ValidCandidates.IsEmpty() ? ValidCandidates : UniqueCandidates;
		if (!ValidCandidates.IsEmpty() || (Structure && !UniqueCandidates.IsEmpty()))
		{
			const int32 PoolCount = FMath::Min(Pool.Num(), 16);
			int32 Index = FMath::Clamp(Candidate, 0, PoolCount - 1);
			if (Candidate == 0 && PreferredTransform && PoolCount > 1)
			{
				const double Hysteresis = FMath::Max(0., static_cast<double>(CVarBuildSnapHysteresis.GetValueOnGameThread()));
				const double MaxScore = Pool[0].Score + Hysteresis;
				for (int32 i = 0; i < PoolCount; ++i)
				{
					if (Pool[i].Score > MaxScore) continue;
					if (Pool[i].Transform.GetLocation().Equals(PreferredTransform->GetLocation(), 2.0)
						&& Pool[i].Transform.GetRotation().Equals(PreferredTransform->GetRotation(), 0.01))
					{
						Index = i;
						break;
					}
				}
			}
			if (View && View->LockedAnchor && View->LockedAnchor->Holds(Result.AimPoint))
			{
				const int32 Match = View->LockedAnchor->FindMatch(Pool, PoolCount);
				if (Match == INDEX_NONE)
				{
					Result.CandidateCount = PoolCount;
					return Result;
				}
				Index = Match;
			}
			if (View && View->ExpectedSnap)
			{
				Index = NGBuildSnap::FindExpected(ValidCandidates, Candidate, *View->ExpectedSnap);
				if (Index == INDEX_NONE) return Result;
			}
			const FSnapCandidate& Picked = Pool[Index];
			Result.Transform = Picked.Transform;
			Result.Target = Picked.Target;
			Result.SnapPoint = Picked.Point;
			Result.SnapNormal = Picked.Normal;
			Result.CandidateIndex = Index;
			Result.CandidateCount = PoolCount;
			Result.bHasTarget = true;
			Result.bSnapped = true;
			Result.bCanPlace = !ValidCandidates.IsEmpty();

			if (DebugLevel > 0)
			{
				const UWorld& World = *Pawn.GetWorld();
				const bool bUsedHull = !SocketTargets.IsEmpty();
				if (const ANGBuiltStructure* TargetStruct = Picked.Target.Get())
				{
					if (const UNGBuildDefinition* TargetDef = TargetStruct->GetDefinition())
					{
						const NGBuildSnap::FHull TargetHull = BuildDefinitionHull(*TargetDef, TargetStruct->GetActorTransform());
						NGBuildSnap::DrawDebugHull(World, TargetHull, FColor::Cyan, FColor(80, 160, 255),
							bUsedHull ? TEXT("Target (Hull)") : TEXT("Target (AABB Snap)"));
					}
				}
				const NGBuildSnap::FHull MovingHull = BuildDefinitionHull(Definition, Result.Transform);
				NGBuildSnap::DrawDebugHull(World, MovingHull,
					Result.bCanPlace ? FColor::Green : FColor::Red, FColor::Yellow, TEXT("Moving"));
				for (int32 i = 0; i < UniqueCandidates.Num(); ++i)
				{
					const FSnapCandidate& Entry = UniqueCandidates[i];
					const bool bIsPicked = Entry.Transform.GetLocation().Equals(Picked.Transform.GetLocation(), 0.5)
						&& Entry.Transform.GetRotation().Equals(Picked.Transform.GetRotation(), 0.005);
					const bool bInValid = ValidCandidates.ContainsByPredicate([&Entry](const FSnapCandidate& V)
					{
						return V.Transform.GetLocation().Equals(Entry.Transform.GetLocation(), 0.5);
					});
					const FColor DotColor = bIsPicked ? FColor::Green : (bInValid ? FColor::Yellow : FColor::Red);
					DrawDebugSphere(&World, Entry.Point, bIsPicked ? 6.f : 3.5f, 8, DotColor, false, 0.f, SDPG_Foreground, 1.f);
					if (bIsPicked)
					{
						DrawDebugDirectionalArrow(&World, Entry.Point, Entry.Point + Entry.Normal * 35.,
							10.f, FColor::Green, false, 0.f, SDPG_Foreground, 2.f);
					}
				}
				if (DebugLevel >= 2)
				{
					DrawDebugClearBoxes(World, Definition, Result.Transform, Result.bCanPlace);
				}
			}
			return Result;
		}
	}

	const FQuat Rotation = GetBuildRotation(Up, nullptr, RotationTicks);
	const FVector Normal = Hit.ImpactNormal;
	const bool bLargeSet = !Structure && bAssembly;
	bool bSupported = true;
	if (bLargeSet)
	{
		Result.Transform = NGBuildSurface::AimAssembly(Bounds, Rotation, Hit.ImpactPoint, Pawn.GetActorLocation(),
			Pawn.GetSimpleCollisionRadius() + SurfaceClearance);
		bSupported = (Normal | Up) >= .5
			&& NGBuildSurface::Settle(*Surface, Definition, Result.Transform, DynamicReach, SurfaceClearance);
		Result.Transform.AddToTranslation(Up * DepthOffset);
		if (DepthOffset > 0.) bSupported = false;
	}
	else
	{
		const FVector Center = Hit.ImpactPoint + Normal * (GetSupportDistance(Bounds, Rotation, Normal) + SurfaceClearance + DepthOffset);
		Result.Transform = FTransform(Rotation, Center - Rotation.RotateVector(Bounds.GetCenter()));
	}
	Result.Target = Structure;
	Result.SnapPoint = Hit.ImpactPoint;
	Result.SnapNormal = Normal;
	Result.bHasTarget = true;
	Result.bCanPlace = bSupported && IsClear(Pawn, Definition, Result.Transform);
	if (DebugLevel > 0)
	{
		const UWorld& World = *Pawn.GetWorld();
		const NGBuildSnap::FHull MovingHull = BuildDefinitionHull(Definition, Result.Transform);
		NGBuildSnap::DrawDebugHull(World, MovingHull,
			Result.bCanPlace ? FColor::Green : FColor::Red, FColor::Yellow, TEXT("Free"));
		if (DebugLevel >= 2)
		{
			DrawDebugClearBoxes(World, Definition, Result.Transform, Result.bCanPlace);
		}
	}
	return Result;
}
