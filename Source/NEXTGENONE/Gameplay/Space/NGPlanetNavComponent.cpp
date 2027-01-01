#include "Gameplay/Space/NGPlanetNavComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Space/NGPlayableAsteroidMesh.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarPlanetNavDebug(
		TEXT("ng.PlanetNav.Debug"),
		0,
		TEXT("Draw 360-degree planetary surface navigation coverage around camera/player (0=off, 1=on)."),
		ECVF_Cheat);

	struct FNavCubeFace
	{
		FVector Normal;
		FVector U;
		FVector V;
	};

	const FNavCubeFace NavFaces[6] = {
		{FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1)},
		{FVector(-1, 0, 0), FVector(0, -1, 0), FVector(0, 0, 1)},
		{FVector(0, 1, 0), FVector(-1, 0, 0), FVector(0, 0, 1)},
		{FVector(0, -1, 0), FVector(1, 0, 0), FVector(0, 0, 1)},
		{FVector(0, 0, 1), FVector(0, 1, 0), FVector(-1, 0, 0)},
		{FVector(0, 0, -1), FVector(0, 1, 0), FVector(1, 0, 0)}
	};

	struct FAStarHeapEntry
	{
		int32 Cell = INDEX_NONE;
		float F = 0.f;
	};

	struct FAStarHeapPredicate
	{
		bool operator()(const FAStarHeapEntry& A, const FAStarHeapEntry& B) const { return A.F < B.F; }
	};
}

UNGPlanetNavComponent::UNGPlanetNavComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UNGPlanetNavComponent::OnRegister()
{
	Super::OnRegister();
	if (UWorld* World = GetWorld())
	{
		if (UNGPlanetNavSubsystem* Subsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			Subsystem->RegisterNav(this);
		}
	}
}

void UNGPlanetNavComponent::OnUnregister()
{
	if (UWorld* World = GetWorld())
	{
		if (UNGPlanetNavSubsystem* Subsystem = World->GetSubsystem<UNGPlanetNavSubsystem>())
		{
			Subsystem->UnregisterNav(this);
		}
	}
	Super::OnUnregister();
}

FVector UNGPlanetNavComponent::GetPlanetCenter() const
{
	return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
}

bool UNGPlanetNavComponent::ContainsPosition(const FVector& WorldPosition) const
{
	if (!IsBuilt() || !GetOwner()) return false;
	return FVector::DistSquared(WorldPosition, GetPlanetCenter()) <= FMath::Square(MaxInfluenceRadius);
}

void UNGPlanetNavComponent::BuildFromSurface(const FNGPlayableAsteroidMesh& Surface, const FVector& InRadii, float InRelief,
	double InInfluencePadding, const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& BlockingOutcrops)
{
	AActor* Owner = GetOwner();
	if (!Owner) return;

	Resolution = FMath::Clamp(GridResolution, 16, 128);
	Radii = InRadii.GetAbs().ComponentMax(FVector(1.0));
	const FTransform OwnerTransform = Owner->GetActorTransform();
	const FVector Center = OwnerTransform.GetLocation();
	const double MaxAxis = (Radii * OwnerTransform.GetScale3D().GetAbs()).GetAbsMax();
	MaxInfluenceRadius = MaxAxis * (1.0 + FMath::Clamp(static_cast<double>(InRelief), 0.0, 0.2)) + FMath::Max(1000.0, InInfluencePadding);

	const int32 Side = Resolution + 1;
	const int32 VertsPerFace = Side * Side;
	const int32 ExpectedVerts = 6 * VertsPerFace;
	if (Surface.Vertices.Num() < ExpectedVerts || Surface.Normals.Num() < ExpectedVerts)
	{
		Cells.Reset();
		Resolution = 0;
		return;
	}

	const int32 TotalCells = 6 * Resolution * Resolution;
	Cells.SetNum(TotalCells);
	VisitStamp.SetNumZeroed(TotalCells);
	GScore.SetNumUninitialized(TotalCells);
	FScore.SetNumUninitialized(TotalCells);
	CameFrom.SetNumUninitialized(TotalCells);
	ClosedFlag.SetNumZeroed(TotalCells);
	SearchSerial = 0;

	const float WalkableCos = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxWalkableSlopeDegrees, 15.f, 75.f)));
	for (int32 Face = 0; Face < 6; ++Face)
	{
		const int32 VertBase = Face * VertsPerFace;
		const int32 CellBase = Face * Resolution * Resolution;
		for (int32 Y = 0; Y < Resolution; ++Y)
		{
			for (int32 X = 0; X < Resolution; ++X)
			{
				const int32 A = VertBase + Y * Side + X;
				const int32 B = A + 1;
				const int32 C = A + Side;
				const int32 D = C + 1;
				const FVector LocalPos = (Surface.Vertices[A] + Surface.Vertices[B] + Surface.Vertices[C] + Surface.Vertices[D]) * 0.25;
				const FVector LocalNormal = (Surface.Normals[A] + Surface.Normals[B] + Surface.Normals[C] + Surface.Normals[D]).GetSafeNormal();
				const FVector WorldPos = OwnerTransform.TransformPosition(LocalPos);
				const FVector WorldNormal = OwnerTransform.TransformVectorNoScale(LocalNormal).GetSafeNormal();
				const FVector RadialUp = (WorldPos - Center).GetSafeNormal();
				const float Alignment = static_cast<float>(FVector::DotProduct(WorldNormal, RadialUp));

				FNGPlanetNavCell& Cell = Cells[CellBase + Y * Resolution + X];
				Cell.WorldPosition = WorldPos;
				Cell.WorldNormal = WorldNormal;
				Cell.bTerrainWalkable = Alignment >= WalkableCos ? 1 : 0;
				Cell.SlopePenalty = FMath::Clamp(1.f - Alignment, 0.f, 0.5f) * 1.5f;
				Cell.ObstacleCount = 0;
			}
		}
	}

	for (const UInstancedStaticMeshComponent* Instances : BlockingOutcrops)
	{
		if (!IsValid(Instances) || Instances->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		const UStaticMesh* StaticMesh = Instances->GetStaticMesh();
		if (!StaticMesh) continue;
		const FBoxSphereBounds LocalBounds = StaticMesh->GetBounds();
		const double BaseRadius = LocalBounds.BoxExtent.GetAbsMax();
		const int32 InstanceCount = Instances->GetInstanceCount();
		for (int32 Index = 0; Index < InstanceCount; ++Index)
		{
			FTransform InstanceTransform;
			if (!Instances->GetInstanceTransform(Index, InstanceTransform, true)) continue;
			const float WorldRadius = static_cast<float>(BaseRadius * InstanceTransform.GetScale3D().GetAbsMax());
			if (WorldRadius < MinObstacleRadius) continue;
			const FVector WorldOrigin = InstanceTransform.TransformPosition(LocalBounds.Origin);
			MarkObstacleSphere(WorldOrigin, WorldRadius * 0.72f, true);
		}
	}
}

void UNGPlanetNavComponent::BuildFromParameters(const FVector& InRadii, int32 Seed, float InRelief, int32 CraterCount, double InInfluencePadding)
{
	FNGPlayableAsteroidMesh Surface;
	const FVector ActorScale = GetOwner() ? GetOwner()->GetActorScale3D() : FVector::OneVector;
	Surface.Generate(InRadii, FMath::Clamp(GridResolution, 16, 128), Seed, InRelief, CraterCount, 0.f, ActorScale);
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> EmptyOutcrops;
	BuildFromSurface(Surface, InRadii, InRelief, InInfluencePadding, EmptyOutcrops);
}

int32 UNGPlanetNavComponent::DirectionToCell(const FVector& CubeDirection) const
{
	if (Resolution <= 0) return INDEX_NONE;
	const double Largest = CubeDirection.GetAbsMax();
	if (Largest <= UE_DOUBLE_SMALL_NUMBER) return INDEX_NONE;

	const FVector Cube = CubeDirection / Largest;
	int32 BestFace = 0;
	double BestDot = -2.0;
	for (int32 Face = 0; Face < 6; ++Face)
	{
		const double Dot = FVector::DotProduct(Cube, NavFaces[Face].Normal);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			BestFace = Face;
		}
	}
	const FNavCubeFace& Face = NavFaces[BestFace];
	const double U = (FVector::DotProduct(Cube, Face.U) + 1.0) * 0.5 * Resolution;
	const double V = (FVector::DotProduct(Cube, Face.V) + 1.0) * 0.5 * Resolution;
	const int32 X = FMath::Clamp(FMath::FloorToInt(U), 0, Resolution - 1);
	const int32 Y = FMath::Clamp(FMath::FloorToInt(V), 0, Resolution - 1);
	return (BestFace * Resolution + Y) * Resolution + X;
}

int32 UNGPlanetNavComponent::WorldToCell(const FVector& WorldPosition) const
{
	if (!IsBuilt() || !GetOwner()) return INDEX_NONE;
	const FVector LocalPos = GetOwner()->GetActorTransform().InverseTransformPosition(WorldPosition);
	return DirectionToCell(LocalPos / Radii);
}

int32 UNGPlanetNavComponent::GetNeighbors(int32 CellIndex, int32 OutNeighbors[8]) const
{
	const int32 CellsPerFace = Resolution * Resolution;
	const int32 FaceIndex = CellIndex / CellsPerFace;
	const int32 Rem = CellIndex % CellsPerFace;
	const int32 Y = Rem / Resolution;
	const int32 X = Rem % Resolution;
	const FNavCubeFace& Face = NavFaces[FaceIndex];
	const double InvRes = 1.0 / static_cast<double>(Resolution);

	int32 Count = 0;
	static const int32 Offsets[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
	for (int32 DirIndex = 0; DirIndex < 8; ++DirIndex)
	{
		const int32 NX = X + Offsets[DirIndex][0];
		const int32 NY = Y + Offsets[DirIndex][1];
		int32 Neighbor = INDEX_NONE;
		if (NX >= 0 && NX < Resolution && NY >= 0 && NY < Resolution)
		{
			Neighbor = (FaceIndex * Resolution + NY) * Resolution + NX;
		}
		else
		{
			const double U = (static_cast<double>(NX) + 0.5) * InvRes * 2.0 - 1.0;
			const double V = (static_cast<double>(NY) + 0.5) * InvRes * 2.0 - 1.0;
			Neighbor = DirectionToCell(Face.Normal + Face.U * U + Face.V * V);
		}
		if (Neighbor == INDEX_NONE || Neighbor == CellIndex) continue;
		bool bDuplicate = false;
		for (int32 Existing = 0; Existing < Count; ++Existing)
		{
			if (OutNeighbors[Existing] == Neighbor)
			{
				bDuplicate = true;
				break;
			}
		}
		if (!bDuplicate) OutNeighbors[Count++] = Neighbor;
	}
	return Count;
}

int32 UNGPlanetNavComponent::FindNearestWalkableCell(int32 StartCell, int32 MaxRings) const
{
	if (!Cells.IsValidIndex(StartCell)) return INDEX_NONE;
	if (Cells[StartCell].IsWalkable()) return StartCell;
	if (MaxRings <= 0) return INDEX_NONE;

	TArray<int32, TInlineAllocator<64>> Frontier;
	TArray<int32, TInlineAllocator<64>> NextFrontier;
	TSet<int32> Visited;
	Frontier.Add(StartCell);
	Visited.Add(StartCell);

	const FVector OriginPos = Cells[StartCell].WorldPosition;
	int32 BestCell = INDEX_NONE;
	double BestDistSq = TNumericLimits<double>::Max();

	for (int32 Ring = 0; Ring < MaxRings && Frontier.Num() > 0; ++Ring)
	{
		NextFrontier.Reset();
		for (int32 Current : Frontier)
		{
			int32 Neighbors[8];
			const int32 Count = GetNeighbors(Current, Neighbors);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 Neighbor = Neighbors[Index];
				if (Visited.Contains(Neighbor)) continue;
				Visited.Add(Neighbor);
				if (Cells[Neighbor].IsWalkable())
				{
					const double DistSq = FVector::DistSquared(OriginPos, Cells[Neighbor].WorldPosition);
					if (DistSq < BestDistSq)
					{
						BestDistSq = DistSq;
						BestCell = Neighbor;
					}
				}
				else
				{
					NextFrontier.Add(Neighbor);
				}
			}
		}
		if (BestCell != INDEX_NONE) return BestCell;
		Swap(Frontier, NextFrontier);
	}
	return BestCell;
}

bool UNGPlanetNavComponent::ProjectPoint(const FVector& WorldPosition, FVector& OutSurfacePoint, FVector& OutNormal, int32 MaxSearchRings) const
{
	const int32 RawCell = WorldToCell(WorldPosition);
	const int32 WalkableCell = FindNearestWalkableCell(RawCell, MaxSearchRings);
	if (!Cells.IsValidIndex(WalkableCell)) return false;
	OutSurfacePoint = Cells[WalkableCell].WorldPosition;
	OutNormal = Cells[WalkableCell].WorldNormal;
	return true;
}

bool UNGPlanetNavComponent::IsLocationWalkable(const FVector& WorldPosition) const
{
	const int32 Cell = WorldToCell(WorldPosition);
	return Cells.IsValidIndex(Cell) && Cells[Cell].IsWalkable();
}

void UNGPlanetNavComponent::MarkObstacleSphere(const FVector& WorldCenter, float Radius, bool bBlocked)
{
	if (!IsBuilt() || Radius <= 0.f) return;
	const int32 SeedCell = WorldToCell(WorldCenter);
	if (!Cells.IsValidIndex(SeedCell)) return;

	const double EffectiveRadiusSq = FMath::Square(static_cast<double>(Radius + AgentPaddingRadius));
	TArray<int32, TInlineAllocator<64>> Queue;
	TSet<int32> Visited;
	Queue.Add(SeedCell);
	Visited.Add(SeedCell);

	for (int32 Head = 0; Head < Queue.Num() && Head < 128; ++Head)
	{
		const int32 Current = Queue[Head];
		FNGPlanetNavCell& Cell = Cells[Current];
		if (FVector::DistSquared(WorldCenter, Cell.WorldPosition) > EffectiveRadiusSq && Current != SeedCell)
		{
			continue;
		}
		if (bBlocked)
		{
			if (Cell.ObstacleCount < MAX_uint16) ++Cell.ObstacleCount;
		}
		else if (Cell.ObstacleCount > 0)
		{
			--Cell.ObstacleCount;
		}

		int32 Neighbors[8];
		const int32 Count = GetNeighbors(Current, Neighbors);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Neighbor = Neighbors[Index];
			if (!Visited.Contains(Neighbor) && FVector::DistSquared(WorldCenter, Cells[Neighbor].WorldPosition) <= EffectiveRadiusSq)
			{
				Visited.Add(Neighbor);
				Queue.Add(Neighbor);
			}
		}
	}
}

bool UNGPlanetNavComponent::IsSegmentWalkable(int32 CellA, int32 CellB) const
{
	if (!Cells.IsValidIndex(CellA) || !Cells.IsValidIndex(CellB)) return false;
	const FVector PosA = Cells[CellA].WorldPosition;
	const FVector PosB = Cells[CellB].WorldPosition;
	constexpr int32 Samples = 4;
	for (int32 Step = 1; Step < Samples; ++Step)
	{
		const float Alpha = static_cast<float>(Step) / static_cast<float>(Samples);
		const int32 MidCell = WorldToCell(FMath::Lerp(PosA, PosB, Alpha));
		if (!Cells.IsValidIndex(MidCell) || !Cells[MidCell].IsWalkable()) return false;
	}
	return true;
}

bool UNGPlanetNavComponent::FindPath(const FVector& StartWorld, const FVector& GoalWorld, TArray<FVector>& OutWaypoints, int32 MaxExpansions) const
{
	OutWaypoints.Reset();
	if (!IsBuilt()) return false;

	const int32 RawGoalCell = WorldToCell(GoalWorld);
	const int32 StartCell = FindNearestWalkableCell(WorldToCell(StartWorld), 3);
	const int32 GoalCell = FindNearestWalkableCell(RawGoalCell, 4);
	if (!Cells.IsValidIndex(StartCell) || !Cells.IsValidIndex(GoalCell)) return false;

	auto ResolveExactGoal = [&]() -> FVector
	{
		if (RawGoalCell == GoalCell && Cells[GoalCell].IsWalkable())
		{
			const FVector& CellPos = Cells[GoalCell].WorldPosition;
			const FVector& CellNormal = Cells[GoalCell].WorldNormal;
			return GoalWorld - CellNormal * FVector::DotProduct(GoalWorld - CellPos, CellNormal);
		}
		return Cells[GoalCell].WorldPosition;
	};

	if (StartCell == GoalCell)
	{
		OutWaypoints.Add(ResolveExactGoal());
		return true;
	}

	++SearchSerial;
	if (SearchSerial == 0)
	{
		VisitStamp.Init(0, Cells.Num());
		SearchSerial = 1;
	}

	const FVector GoalPos = Cells[GoalCell].WorldPosition;
	VisitStamp[StartCell] = SearchSerial;
	GScore[StartCell] = 0.f;
	FScore[StartCell] = static_cast<float>(FVector::Dist(Cells[StartCell].WorldPosition, GoalPos));
	CameFrom[StartCell] = INDEX_NONE;
	ClosedFlag[StartCell] = 0;

	TArray<FAStarHeapEntry> OpenHeap;
	OpenHeap.Reserve(256);
	OpenHeap.HeapPush({StartCell, FScore[StartCell]}, FAStarHeapPredicate());

	int32 BestFallbackCell = StartCell;
	float BestFallbackDist = FScore[StartCell];
	bool bReachedGoal = false;
	int32 Expansions = 0;

	while (!OpenHeap.IsEmpty() && Expansions < MaxExpansions)
	{
		FAStarHeapEntry Top;
		OpenHeap.HeapPop(Top, FAStarHeapPredicate(), EAllowShrinking::No);
		const int32 Current = Top.Cell;
		if (ClosedFlag[Current]) continue;
		ClosedFlag[Current] = 1;
		++Expansions;

		if (Current == GoalCell)
		{
			bReachedGoal = true;
			break;
		}

		const FVector CurrentPos = Cells[Current].WorldPosition;
		const float CurrentDistToGoal = static_cast<float>(FVector::Dist(CurrentPos, GoalPos));
		if (CurrentDistToGoal < BestFallbackDist)
		{
			BestFallbackDist = CurrentDistToGoal;
			BestFallbackCell = Current;
		}

		int32 Neighbors[8];
		const int32 NeighborCount = GetNeighbors(Current, Neighbors);
		for (int32 Index = 0; Index < NeighborCount; ++Index)
		{
			const int32 Neighbor = Neighbors[Index];
			if (!Cells[Neighbor].IsWalkable()) continue;
			if (VisitStamp[Neighbor] == SearchSerial && ClosedFlag[Neighbor]) continue;

			const float StepCost = static_cast<float>(FVector::Dist(CurrentPos, Cells[Neighbor].WorldPosition)) * (1.f + Cells[Neighbor].SlopePenalty);
			const float TentativeG = GScore[Current] + StepCost;
			if (VisitStamp[Neighbor] != SearchSerial || TentativeG < GScore[Neighbor])
			{
				VisitStamp[Neighbor] = SearchSerial;
				ClosedFlag[Neighbor] = 0;
				CameFrom[Neighbor] = Current;
				GScore[Neighbor] = TentativeG;
				const float H = static_cast<float>(FVector::Dist(Cells[Neighbor].WorldPosition, GoalPos));
				FScore[Neighbor] = TentativeG + H;
				OpenHeap.HeapPush({Neighbor, FScore[Neighbor]}, FAStarHeapPredicate());
			}
		}
	}

	const int32 EndCell = bReachedGoal ? GoalCell : BestFallbackCell;
	if (!bReachedGoal && EndCell == StartCell) return false;

	TArray<int32> ReversedCells;
	for (int32 Node = EndCell; Node != INDEX_NONE && Node != StartCell; Node = CameFrom[Node])
	{
		ReversedCells.Add(Node);
		if (ReversedCells.Num() > MaxExpansions) break;
	}
	if (ReversedCells.IsEmpty()) return false;

	TArray<int32> ForwardCells;
	ForwardCells.Reserve(ReversedCells.Num());
	for (int32 Index = ReversedCells.Num() - 1; Index >= 0; --Index)
	{
		ForwardCells.Add(ReversedCells[Index]);
	}

	int32 AnchorCell = StartCell;
	int32 Cursor = 0;
	while (Cursor < ForwardCells.Num())
	{
		int32 Farthest = Cursor;
		const int32 MaxLookahead = FMath::Min(ForwardCells.Num() - 1, Cursor + 4);
		for (int32 Candidate = MaxLookahead; Candidate > Cursor; --Candidate)
		{
			if (IsSegmentWalkable(AnchorCell, ForwardCells[Candidate]))
			{
				Farthest = Candidate;
				break;
			}
		}
		OutWaypoints.Add(Cells[ForwardCells[Farthest]].WorldPosition);
		AnchorCell = ForwardCells[Farthest];
		Cursor = Farthest + 1;
	}

	if (bReachedGoal && !OutWaypoints.IsEmpty())
	{
		OutWaypoints.Last() = ResolveExactGoal();
	}

	return !OutWaypoints.IsEmpty();
}

bool UNGPlanetNavComponent::HasRoute(const FVector& StartWorld, const FVector& GoalWorld, int32 MaxExpansions) const
{
	TArray<FVector> Path;
	return FindPath(StartWorld, GoalWorld, Path, MaxExpansions);
}

bool UNGPlanetNavComponent::FindRandomReachablePoint(const FVector& OriginWorld, float MinRadius, float MaxRadius, FVector& OutPoint, int32 MaxAttempts) const
{
	if (!IsBuilt() || MaxRadius < MinRadius || MaxRadius <= 0.f) return false;
	const FVector Up = (OriginWorld - GetPlanetCenter()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector TangentA = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	const FVector TangentB = FVector::CrossProduct(Up, TangentA).GetSafeNormal();

	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		const float Angle = FMath::FRandRange(-PI, PI);
		const float Dist = FMath::FRandRange(MinRadius, MaxRadius);
		const FVector Probe = OriginWorld + (TangentA * FMath::Cos(Angle) + TangentB * FMath::Sin(Angle)) * Dist;
		FVector Projected, Normal;
		if (!ProjectPoint(Probe, Projected, Normal, 2)) continue;
		const double ActualDist = FVector::Dist(OriginWorld, Projected);
		if (ActualDist < MinRadius * 0.75 || ActualDist > MaxRadius * 1.25) continue;
		OutPoint = Projected;
		return true;
	}
	return false;
}

void UNGPlanetNavComponent::FindTacticalPoints(const FVector& OriginWorld, const FVector& TargetWorld, bool bHasTarget,
	float MinTargetDist, float MaxTargetDist, int32 MaxResults, TArray<TPair<FVector, float>>& OutScoredPoints) const
{
	OutScoredPoints.Reset();
	if (!IsBuilt() || MaxResults <= 0) return;

	const FVector Center = GetPlanetCenter();
	const FVector Anchor = bHasTarget ? TargetWorld : OriginWorld;
	const FVector Up = (OriginWorld - Center).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector TangentA = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	const FVector TangentB = FVector::CrossProduct(Up, TangentA).GetSafeNormal();

	const float SafeMin = FMath::Max(250.f, MinTargetDist);
	const float SafeMax = FMath::Max(SafeMin + 200.f, MaxTargetDist);
	const float IdealDist = (SafeMin + SafeMax) * 0.5f;
	const float HalfSpan = FMath::Max(100.f, (SafeMax - SafeMin) * 0.5f);

	const UWorld* World = GetWorld();
	constexpr int32 Rings = 2;
	constexpr int32 Sectors = 12;
	TSet<int32> UsedCells;

	for (int32 Ring = 0; Ring < Rings; ++Ring)
	{
		const float RingRadius = FMath::Lerp(SafeMin + 150.f, SafeMax - 150.f, Rings > 1 ? static_cast<float>(Ring) / (Rings - 1) : 0.5f);
		for (int32 Sector = 0; Sector < Sectors; ++Sector)
		{
			const float Angle = (2.f * PI * Sector) / Sectors + Ring * (PI / Sectors);
			const FVector Probe = OriginWorld + (TangentA * FMath::Cos(Angle) + TangentB * FMath::Sin(Angle)) * RingRadius;
			const int32 CellIdx = FindNearestWalkableCell(WorldToCell(Probe), 1);
			if (!Cells.IsValidIndex(CellIdx) || UsedCells.Contains(CellIdx)) continue;
			UsedCells.Add(CellIdx);

			const FVector Candidate = Cells[CellIdx].WorldPosition;
			const float DistFromOrigin = static_cast<float>(FVector::Dist(OriginWorld, Candidate));
			if (DistFromOrigin < 250.f) continue;

			float Score = 0.5f;
			if (bHasTarget)
			{
				const float DistToTarget = static_cast<float>(FVector::Dist(Anchor, Candidate));
				const float RangeFit = 1.f - FMath::Clamp(FMath::Abs(DistToTarget - IdealDist) / HalfSpan, 0.f, 1.f);
				Score = RangeFit * 0.65f;
				if (World)
				{
					FHitResult Hit;
					const FVector Eye = Candidate + Cells[CellIdx].WorldNormal * 140.f;
					const FVector TargetEye = Anchor + (Anchor - Center).GetSafeNormal() * 110.f;
					FCollisionQueryParams Params(SCENE_QUERY_STAT(NGPlanetNavLOS), false);
					if (!World->LineTraceSingleByChannel(Hit, Eye, TargetEye, ECC_Visibility, Params))
					{
						Score += 0.35f;
					}
				}
			}
			else
			{
				Score = FMath::Clamp(DistFromOrigin / SafeMax, 0.1f, 1.f);
			}
			OutScoredPoints.Emplace(Candidate, Score);
		}
	}

	OutScoredPoints.Sort([](const TPair<FVector, float>& A, const TPair<FVector, float>& B) { return A.Value > B.Value; });
	if (OutScoredPoints.Num() > MaxResults)
	{
		OutScoredPoints.SetNum(MaxResults);
	}
}

void UNGPlanetNavComponent::DrawDebugAround(const FVector& FocusWorld, float ViewRadius) const
{
	UWorld* World = GetWorld();
	if (!World || !IsBuilt()) return;
	const double RadiusSq = FMath::Square(static_cast<double>(ViewRadius));
	const FVector Center = GetPlanetCenter();
	for (const FNGPlanetNavCell& Cell : Cells)
	{
		if (FVector::DistSquared(FocusWorld, Cell.WorldPosition) > RadiusSq) continue;
		const FVector Up = (Cell.WorldPosition - Center).GetSafeNormal();
		const FVector DrawPos = Cell.WorldPosition + Up * 30.0;
		const FColor Color = Cell.IsWalkable() ? FColor(40, 220, 80) : FColor(220, 55, 55);
		DrawDebugPoint(World, DrawPos, Cell.IsWalkable() ? 7.f : 5.f, Color, false, 0.15f);
	}
}

void UNGPlanetNavSubsystem::RegisterNav(UNGPlanetNavComponent* Nav)
{
	if (IsValid(Nav) && Nav->GetWorld() == GetWorld())
	{
		NavComponents.AddUnique(Nav);
	}
}

void UNGPlanetNavSubsystem::UnregisterNav(UNGPlanetNavComponent* Nav)
{
	NavComponents.RemoveAllSwap([Nav](const auto& Entry) { return !Entry.IsValid() || Entry.Get() == Nav; });
}

UNGPlanetNavComponent* UNGPlanetNavSubsystem::FindNavForLocation(const FVector& WorldPosition) const
{
	UNGPlanetNavComponent* Best = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();
	for (const auto& Entry : NavComponents)
	{
		UNGPlanetNavComponent* Nav = Entry.Get();
		if (!Nav || !Nav->ContainsPosition(WorldPosition)) continue;
		const double DistSq = FVector::DistSquared(WorldPosition, Nav->GetPlanetCenter());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Nav;
		}
	}
	return Best;
}

TStatId UNGPlanetNavSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNGPlanetNavSubsystem, STATGROUP_Tickables);
}

bool UNGPlanetNavSubsystem::IsTickable() const
{
	return CVarPlanetNavDebug.GetValueOnGameThread() != 0 && !NavComponents.IsEmpty();
}

void UNGPlanetNavSubsystem::Tick(float DeltaTime)
{
	if (CVarPlanetNavDebug.GetValueOnGameThread() == 0) return;
	UWorld* World = GetWorld();
	if (!World) return;

	FVector Focus = FVector::ZeroVector;
	bool bHasFocus = false;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (const APlayerController* PC = It->Get(); PC && PC->IsLocalController())
		{
			FRotator ViewRot;
			PC->GetPlayerViewPoint(Focus, ViewRot);
			bHasFocus = true;
			break;
		}
	}
	for (const auto& Entry : NavComponents)
	{
		if (const UNGPlanetNavComponent* Nav = Entry.Get(); Nav && Nav->IsBuilt())
		{
			Nav->DrawDebugAround(bHasFocus ? Focus : Nav->GetPlanetCenter());
		}
	}
}
