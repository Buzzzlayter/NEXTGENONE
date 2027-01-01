#pragma once

#include "Gameplay/Building/NGBuildPlacement.h"

namespace NGFastBuilding
{
	FNGBuildPlacement Find(const APawn& Pawn, const UNGBuildDefinition& Definition,
		const ANGBuiltStructure* Anchor, const FNGBuildView& View);
}
