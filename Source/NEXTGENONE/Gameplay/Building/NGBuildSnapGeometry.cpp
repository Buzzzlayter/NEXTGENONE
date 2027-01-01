#include "Gameplay/Building/NGBuildSnapGeometry.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "CompGeom/ConvexHull3.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodySetup.h"

namespace NGBuildSnap
{
	const TCHAR* LexToString(EHullSource Source)
	{
		switch (Source)
		{
		case EHullSource::Sockets: return TEXT("Sockets");
		case EHullSource::SimpleCollision: return TEXT("SimpleCollision");
		case EHullSource::TriMesh: return TEXT("TriMesh");
		case EHullSource::BoundingBox: return TEXT("BoundingBox");
		case EHullSource::Points: return TEXT("Points");
		default: return TEXT("None");
		}
	}

	void DrawDebugHull(const UWorld& World, const FHull& Hull, const FColor& EdgeColor,
		const FColor& NormalColor, const FString& Label, float Duration, float Thickness)
	{
		if (!Hull.Bounds.IsValid) return;
		for (const FEdge& Edge : Hull.Edges)
		{
			DrawDebugLine(&World, Edge.A, Edge.B, EdgeColor, false, Duration, SDPG_Foreground, Thickness);
		}
		for (const FVertex& Vertex : Hull.Vertices)
		{
			DrawDebugPoint(&World, Vertex.Point, 6.f, EdgeColor, false, Duration, SDPG_Foreground);
		}
		const double NormalLen = FMath::Clamp(Hull.Bounds.GetExtent().GetMin() * 0.35, 12., 35.);
		for (const FFace& Face : Hull.Faces)
		{
			DrawDebugDirectionalArrow(&World, Face.Center, Face.Center + Face.Normal * NormalLen,
				8.f, NormalColor, false, Duration, SDPG_Foreground, Thickness * 0.8f);
		}
		if (!Label.IsEmpty())
		{
			const FString Info = FString::Printf(TEXT("%s [%s | F:%d E:%d V:%d]"),
				*Label, LexToString(Hull.Source), Hull.Faces.Num(), Hull.Edges.Num(), Hull.Vertices.Num());
			DrawDebugString(&World, Hull.Bounds.GetCenter() + FVector(0., 0., Hull.Bounds.GetExtent().Z + 18.),
				Info, nullptr, EdgeColor, Duration, true, 1.f);
		}
	}
	FHull FHull::FromPoints(TConstArrayView<FVector> Points)
	{
		FHull Result;
		if (Points.Num() < 4) return Result;
		UE::Geometry::TConvexHull3<double> Hull;
		Hull.bSaveTriangleNeighbors = true;
		Hull.SimplificationSettings.MaxHullVertices = 64;
		const auto GetPoint = [Points](int32 Index) { return Points[Index]; };
		if (!Hull.Solve(Points.Num(), GetPoint) || !Hull.IsSolutionAvailable()) return Result;

		TMap<int32, int32> VertexMap;
		TMap<FIntPoint, int32> EdgeMap;
		FVector Interior = FVector::ZeroVector;
		for (const FVector& Point : Points) Interior += Point;
		Interior /= Points.Num();
		Hull.GetSimplifiedFaces([&](TArray<int32>& Polygon, FVector Normal)
		{
			if (Polygon.Num() < 3 || !Normal.Normalize()) return;
			if ((Normal | (Points[Polygon[0]] - Interior)) < 0.) Normal *= -1.;
			FFace& Face = Result.Faces.AddDefaulted_GetRef();
			Face.Center = FVector::ZeroVector;
			Face.Normal = Normal;
			int32 Prev = Polygon.Last();
			for (int32 Index : Polygon)
			{
				int32& Vertex = VertexMap.FindOrAdd(Index, INDEX_NONE);
				if (Vertex == INDEX_NONE)
				{
					Vertex = Result.Vertices.Add({Points[Index], FVector::ZeroVector});
					Result.Bounds += Points[Index];
				}
				Result.Vertices[Vertex].Normal += Normal;
				Face.Vertices.Add(Vertex);
				Face.Center += Points[Index];
				const FIntPoint Key(FMath::Min(Prev, Index), FMath::Max(Prev, Index));
				int32& Edge = EdgeMap.FindOrAdd(Key, INDEX_NONE);
				if (Edge == INDEX_NONE)
					Edge = Result.Edges.Add({Points[Prev], Points[Index], FVector::ZeroVector});
				Result.Edges[Edge].Normal += Normal;
				Prev = Index;
			}
			Face.Center /= Polygon.Num();
		}, GetPoint, 1., .1);
		if (Result.Faces.Num() < 4) return FHull{};
		for (FVertex& Vertex : Result.Vertices) Vertex.Normal.Normalize();
		for (FEdge& Edge : Result.Edges) Edge.Normal.Normalize();
		Result.Source = EHullSource::Points;
		return Result;
	}

	static void AddBox(TArray<FVector>& Points, const FVector& Extent, const FTransform& Transform)
	{
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const FVector Signs(Index & 1 ? 1. : -1., Index & 2 ? 1. : -1., Index & 4 ? 1. : -1.);
			Points.Add(Transform.TransformPosition(Signs * Extent));
		}
	}

	const FHull& FHull::ForMesh(const UStaticMesh& Mesh)
	{
		check(IsInGameThread());
		struct FCachedHull
		{
			FGuid BodyId;
			uint32 Sockets = 0;
			FHull Shape;
		};
		static TMap<TWeakObjectPtr<const UStaticMesh>, FCachedHull> Cache;
		UBodySetup* Body = Mesh.GetBodySetup();
		const FGuid Id = Body ? Body->BodySetupGuid : FGuid{};
		TArray<FVector> Points;
		uint32 SocketHash = 0;
		for (const UStaticMeshSocket* Socket : Mesh.Sockets)
		{
			if (Socket && (Socket->Tag.StartsWith(TEXT("Snap_")) || Socket->SocketName.ToString().StartsWith(TEXT("Snap_"))))
			{
				Points.Add(Socket->RelativeLocation);
				SocketHash = HashCombineFast(SocketHash, GetTypeHash(Socket->RelativeLocation));
			}
		}

		if (const auto* Cached = Cache.Find(&Mesh); Cached && Cached->BodyId == Id && Cached->Sockets == SocketHash)
			return Cached->Shape;
		for (auto It = Cache.CreateIterator(); It; ++It)
			if (!It.Key().IsValid()) It.RemoveCurrent();
		FCachedHull& Entry = Cache.FindOrAdd(&Mesh);
		Entry.BodyId = Id;
		Entry.Sockets = SocketHash;
		Entry.Shape = FromPoints(Points);
		if (Entry.Shape.Bounds.IsValid)
		{
			Entry.Shape.Source = EHullSource::Sockets;
		}
		if (!Entry.Shape.Bounds.IsValid && Body)
		{
			Points.Reset();
			for (const FKBoxElem& Box : Body->AggGeom.BoxElems)
				AddBox(Points, FVector(Box.X, Box.Y, Box.Z) * .5, Box.GetTransform());
			for (const FKConvexElem& Hull : Body->AggGeom.ConvexElems)
				for (const FVector& Vertex : Hull.VertexData)
					Points.Add(Hull.GetTransform().TransformPosition(Vertex));
			EHullSource BodySource = EHullSource::SimpleCollision;
			if (Points.IsEmpty())
			{
				BodySource = EHullSource::TriMesh;
				if (!Body->bCreatedPhysicsMeshes) Body->CreatePhysicsMeshes();
				for (const auto& TriMesh : Body->TriMeshGeometries)
				{
					if (!TriMesh) continue;
					const auto& Particles = TriMesh->Particles();
					const int32 Count = Particles.Size();
					Points.Reserve(Points.Num() + Count);
					for (int32 Index = 0; Index < Count; ++Index)
						Points.Emplace(Particles.GetX(Index));
				}
			}
			Entry.Shape = FromPoints(Points);
			if (Entry.Shape.Bounds.IsValid)
			{
				Entry.Shape.Source = BodySource;
			}
		}
		if (!Entry.Shape.Bounds.IsValid)
		{
			Points.Reset();
			const FBox Box = Mesh.GetBoundingBox();
			if (Box.IsValid)
			{
				AddBox(Points, Box.GetExtent(), FTransform(Box.GetCenter()));
				Entry.Shape = FromPoints(Points);
				if (Entry.Shape.Bounds.IsValid)
				{
					Entry.Shape.Source = EHullSource::BoundingBox;
				}
			}
		}
		return Entry.Shape;
	}

	FHull FHull::Transformed(const FTransform& Transform) const
	{
		FHull Result = *this;
		Result.Bounds.Init();
		const auto TransformNormal = [&Transform](const FVector& Normal)
		{
			return Transform.TransformVectorNoScale(Normal / Transform.GetScale3D()).GetSafeNormal();
		};
		for (FVertex& Vertex : Result.Vertices)
		{
			Vertex.Point = Transform.TransformPosition(Vertex.Point);
			Vertex.Normal = TransformNormal(Vertex.Normal);
			Result.Bounds += Vertex.Point;
		}
		for (FEdge& Edge : Result.Edges)
		{
			Edge.A = Transform.TransformPosition(Edge.A);
			Edge.B = Transform.TransformPosition(Edge.B);
			Edge.Normal = TransformNormal(Edge.Normal);
		}
		for (FFace& Face : Result.Faces)
		{
			Face.Center = Transform.TransformPosition(Face.Center);
			Face.Normal = TransformNormal(Face.Normal);
		}
		return Result;
	}

	double FHull::Support(const FVector& Direction) const
	{
		double Maximum = -DBL_MAX;
		for (const FVertex& Vertex : Vertices)
			Maximum = FMath::Max(Maximum, Vertex.Point | Direction);
		return Maximum;
	}

	static double DistanceToFace(const FHull& Shape, const FFace& Face, const FVector& Point)
	{
		double Best = DBL_MAX;
		FVector Previous = Shape.Vertices[Face.Vertices.Last()].Point;
		for (int32 Index : Face.Vertices)
		{
			const FVector& Current = Shape.Vertices[Index].Point;
			const FVector Nearest = FMath::ClosestPointOnTriangleToPoint(Point, Face.Center, Previous, Current);
			Best = FMath::Min(Best, FVector::DistSquared(Nearest, Point));
			Previous = Current;
		}
		return FMath::Sqrt(Best);
	}

	static void ClosestPoints(const FEdge& Fixed, const FEdge& Moving, FVector& FixedPoint, FVector& MovingPoint)
	{
		const FVector A = Fixed.B - Fixed.A;
		const FVector B = Moving.B - Moving.A;
		const double Ratio = A.Size() / B.Size();
		FixedPoint = Fixed.A + A * .5;
		MovingPoint = Moving.A + B * .5;
		for (int32 DivB = 1; DivB <= 10; ++DivB)
		{
			const int32 DivA = FMath::RoundToInt(Ratio * DivB);
			if (DivA < 1 || DivA > 10 || !FMath::IsNearlyEqual(Ratio * DivB, double(DivA), .01)) continue;
			if (DivA == 1 && DivB == 1) return;
			double Best = DBL_MAX;
			for (int32 I = 0; I < DivA; ++I)
			{
				const FVector P = Fixed.A + A * ((I + .5) / DivA);
				for (int32 J = 0; J < DivB; ++J)
				{
					const FVector Q = Moving.A + B * ((J + .5) / DivB);
					const double Distance = FVector::DistSquared(P, Q);
					if (Distance < Best)
					{
						Best = Distance;
						FixedPoint = P;
						MovingPoint = Q;
					}
				}
			}
			return;
		}
	}

	static FEdge FaceEdge(const FHull& Hull, const FFace& Face, int32 Index)
	{
		const FVector& P = Hull.Vertices[Face.Vertices[Index]].Point;
		const FVector& Q = Hull.Vertices[Face.Vertices[(Index + 1) % Face.Vertices.Num()]].Point;
		FVector Normal = FVector::CrossProduct(Q - P, Face.Normal).GetSafeNormal();
		if ((Normal | (P - Face.Center)) < 0.) Normal = -Normal;
		return {P, Q, Normal};
	}

	void GetPairs(const FHull& Fixed, const FHull& Moving, const FAim* Aim, TArray<FCandidate>& Out)
	{
		constexpr double DirectSnapDistance = 65.;
		constexpr double NearbySnapDistance = 135.;
		constexpr double Projection = 100.;
		constexpr double NormalLimit = .93969262;
		constexpr double Parallel = .99;
		const double SnapDistance = Aim && !Aim->bDirect ? NearbySnapDistance : DirectSnapDistance;
		const auto Add = [&](const FVector& A, const FVector& B, const FVector& Normal, double Distance)
		{
			const FVector Delta = A - B;
			double Score = Distance;
			if (Aim)
			{
				const double RayDistance = FMath::PointDistToSegment(Delta, FVector::ZeroVector, Aim->Direction * Projection);
				const double ScreenDistance = FVector::CrossProduct(A - Aim->Point, Aim->Direction).Size();
				Score += .08 * Delta.Size() + .04 * RayDistance + .02 * ScreenDistance;
			}
			Out.Add({Delta, A, Normal, Score});
		};

		for (const FFace& A : Fixed.Faces)
		{
			double Score = 0.;
			if (Aim)
			{
				const double Facing = A.Normal | Aim->Normal;
				const double Depth = (Aim->Point - A.Center) | A.Normal;
				if (Aim->bDirect && Facing < -.25) continue;
				if (!Aim->bDirect && (Depth < -1. || FMath::Abs(A.Normal | Aim->Up) > .95)) continue;
				const double Distance = DistanceToFace(Fixed, A, Aim->Point);
				if (Aim->bDirect && Facing > .7)
				{
					Score = SnapDistance + Distance;
				}
				else
				{
					const double Width = Fixed.Support(A.Normal) + Fixed.Support(-A.Normal);
					if (Distance > SnapDistance || Depth < -.225 * Width) continue;
					Score = Distance;
				}
			}
			for (const FFace& B : Moving.Faces)
			{
				if ((A.Normal | B.Normal) > -Parallel) continue;
				Add(A.Center, B.Center, A.Normal, Score);
				if (!Aim) continue;
				for (int32 I = 0; I < A.Vertices.Num(); ++I)
				{
					const FEdge EdgeA = FaceEdge(Fixed, A, I);
					for (int32 J = 0; J < B.Vertices.Num(); ++J)
					{
						const FEdge EdgeB = FaceEdge(Moving, B, J);
						if ((EdgeA.Normal | EdgeB.Normal) < Parallel) continue;
						FVector FixedPoint;
						FVector MovingPoint;
						ClosestPoints(EdgeA, EdgeB, FixedPoint, MovingPoint);
						if ((FixedPoint - MovingPoint).Equals(A.Center - B.Center, .1)) continue;
						Add(FixedPoint, MovingPoint, A.Normal, Score);
					}
				}
			}
		}

		if (!Aim) return;
		for (const FEdge& A : Fixed.Edges)
		{
			const double Distance = FMath::PointDistToSegment(Aim->Point, A.A, A.B);
			if (Distance > SnapDistance) continue;
			const FVector Axis = (A.B - A.A).GetSafeNormal();
			for (const FEdge& B : Moving.Edges)
			{
				if ((A.Normal | B.Normal) > NormalLimit || FMath::Abs(Axis | (B.B - B.A).GetSafeNormal()) < Parallel) continue;
				FVector FixedPoint;
				FVector MovingPoint;
				ClosestPoints(A, B, FixedPoint, MovingPoint);
				Add(FixedPoint, MovingPoint, A.Normal, Distance + SnapDistance + 30.);
			}
		}

		for (const FVertex& A : Fixed.Vertices)
		{
			const double Distance = FVector::Dist(Aim->Point, A.Point);
			if (Distance > SnapDistance) continue;
			for (const FVertex& B : Moving.Vertices)
			{
				if ((A.Normal | B.Normal) > NormalLimit) continue;
				Add(A.Point, B.Point, A.Normal, Distance + SnapDistance + 45.);
			}
		}
	}
}
