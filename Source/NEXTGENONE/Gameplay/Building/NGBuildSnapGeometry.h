#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

namespace NGBuildSnap
{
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

		static FHull FromPoints(TConstArrayView<FVector> Points);
		static const FHull& ForMesh(const UStaticMesh& Mesh);
		FHull Transformed(const FTransform& Transform) const;
		double Support(const FVector& Direction) const;
	};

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
