#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UWorld;

namespace NGBuildSnap
{
	enum class EHullSource : uint8
	{
		None,
		Sockets,
		SimpleCollision,
		TriMesh,
		BoundingBox,
		Points
	};

	struct FVertex
	{
		FVector Point;
		FVector Normal;
	};

	struct FEdge
	{
		FVector A;
		FVector B;
		FVector Normal;
	};

	struct FFace
	{
		FVector Center;
		FVector Normal;
		TArray<int32, TInlineAllocator<4>> Vertices;
	};

	struct NEXTGENONE_API FHull
	{
		TArray<FVertex> Vertices;
		TArray<FEdge> Edges;
		TArray<FFace> Faces;
		FBox Bounds = FBox(ForceInit);
		EHullSource Source = EHullSource::None;

		static FHull FromPoints(TConstArrayView<FVector> Points);
		static const FHull& ForMesh(const UStaticMesh& Mesh);
		FHull Transformed(const FTransform& Transform) const;
		double Support(const FVector& Direction) const;
	};

	NEXTGENONE_API const TCHAR* LexToString(EHullSource Source);
	NEXTGENONE_API void DrawDebugHull(const UWorld& World, const FHull& Hull, const FColor& EdgeColor,
		const FColor& NormalColor, const FString& Label = FString(), float Duration = 0.f, float Thickness = 1.5f);

	struct FCandidate
	{
		FVector Offset;
		FVector Point;
		FVector Normal;
		double Score;
	};

	struct FAim
	{
		FVector Point;
		FVector Normal;
		FVector Direction;
		FVector Up;
		bool bDirect;
	};

	NEXTGENONE_API void GetPairs(const FHull& Fixed, const FHull& Moving, const FAim* Aim, TArray<FCandidate>& Out);
}
