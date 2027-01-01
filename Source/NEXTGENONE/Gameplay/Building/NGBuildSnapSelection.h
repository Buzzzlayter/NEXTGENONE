#pragma once

#include "CoreMinimal.h"
#include <tuple>

namespace NGBuildSnap
{
	// A fixed bucket keeps the comparison transitive even for nearly equal scores.
	inline int64 ScoreBucket(double Score)
	{
		return FMath::RoundToInt64(Score * 1000.);
	}

	inline auto GeometryKey(const FTransform& Transform)
	{
		const FVector P = Transform.GetLocation();
		FQuat Q = Transform.GetRotation();
		// Q and -Q represent the same rotation, including half turns.
		if (std::tie(Q.W, Q.X, Q.Y, Q.Z) < std::tuple{0., 0., 0., 0.}) Q = Q * -1.;
		return std::tuple{P.X, P.Y, P.Z, Q.W, Q.X, Q.Y, Q.Z};
	}

	template<typename T, typename TieBreaker>
	bool RankBefore(const T& A, const T& B, TieBreaker BreakTie)
	{
		const int64 Left = ScoreBucket(A.Score);
		const int64 Right = ScoreBucket(B.Score);
		if (Left != Right) return Left < Right;
		const auto L = GeometryKey(A.Transform);
		const auto R = GeometryKey(B.Transform);
		if (L != R) return L < R;
		const auto PortA = std::tie(A.Point.X, A.Point.Y, A.Point.Z, A.Normal.X, A.Normal.Y, A.Normal.Z);
		const auto PortB = std::tie(B.Point.X, B.Point.Y, B.Point.Z, B.Normal.X, B.Normal.Y, B.Normal.Z);
		return PortA != PortB ? PortA < PortB : BreakTie(A, B);
	}

	inline bool MatchesExpected(const FTransform& Actual, const FTransform& Expected)
	{
		return Actual.GetLocation().Equals(Expected.GetLocation(), 2.)
			&& Actual.GetRotation().Equals(Expected.GetRotation(), .002);
	}

	// Only search the same bounded, validated options available to the player.
	template<typename T>
	int32 FindExpected(const TArray<T>& Valid, int32 Hint, const FTransform& Expected)
	{
		const int32 Count = FMath::Min(Valid.Num(), 16);
		if (Hint >= 0 && Hint < Count && MatchesExpected(Valid[Hint].Transform, Expected)) return Hint;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (MatchesExpected(Valid[Index].Transform, Expected)) return Index;
		}
		return INDEX_NONE;
	}
}
