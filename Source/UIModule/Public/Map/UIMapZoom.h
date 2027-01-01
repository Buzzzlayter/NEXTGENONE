#pragma once

#include "CoreMinimal.h"

namespace UIMapZoom
{
	inline FVector PanStep(const FVector2D& AnchorUV, const FVector& Right, const FVector& Up,
		double PreviousWidth, double NextWidth)
	{
		return (Right * AnchorUV.X - Up * AnchorUV.Y) * (PreviousWidth - NextWidth);
	}
}
