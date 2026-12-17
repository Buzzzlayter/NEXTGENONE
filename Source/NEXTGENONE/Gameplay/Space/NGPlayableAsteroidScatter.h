#pragma once

#include "CoreMinimal.h"
#include "Gameplay/Space/NGPlayableAsteroidMesh.h"

class UStaticMesh;

namespace NGPlayableAsteroidScatter
{
	void Generate(const FNGPlayableAsteroidMesh& Surface, const FVector& ActorScale, int32 Seed, int32 ClusterCount,
		const TArray<UStaticMesh*>& Cliffs, const TArray<UStaticMesh*>& Rocks,
		const TArray<UStaticMesh*>& Minerals, TArray<TArray<FTransform>>& OutInstances);
}
