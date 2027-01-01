#pragma once

#include "CoreMinimal.h"

class ANGBuiltStructure;

struct alignas(16) FNGBuildSnapAnchor
{
	TWeakObjectPtr<ANGBuiltStructure> Target;
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::ZeroVector;
	FVector Aim = FVector::ZeroVector;
	bool bLocked = false;

	bool Holds(const FVector& Impact) const
	{
		return bLocked && Target.IsValid() && FVector::DistSquared(Aim, Impact) <= FMath::Square(8.);
	}

	template<typename CandidateType>
	int32 FindMatch(const TArray<CandidateType>& Pool, int32 Count) const
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const auto& Entry = Pool[Index];
			if (Entry.Target == Target && Entry.Point.Equals(Point, 1.) && (Entry.Normal | Normal) > .99)
				return Index;
		}
		return INDEX_NONE;
	}
};
