#pragma once

#include "CoreMinimal.h"

namespace UIMapZoom
{
	inline double AdvanceWidth(double Width, double Target, double Speed, double DeltaTime)
	{
		const double Remaining = FMath::Exp(-FMath::Max(0., Speed * DeltaTime));
		const double Limit = 6. * FMath::Max(0., DeltaTime);
		const double Step = FMath::Clamp(FMath::Loge(Target / Width) * (1. - Remaining), -Limit, Limit);
		const double Next = Width * FMath::Exp(Step);
		return FMath::Abs(Next - Target) < Target * .0001 ? Target : Next;
	}

	inline FBox2d VisibleRegion(FVector2D Center, double ViewWidth, double CaptureWidth, FVector2D Size)
	{
		const FVector2D Half = Size * (.5 * ViewWidth / (CaptureWidth * FMath::Max(Size.X, Size.Y)));
		return FBox2d(Center - Half, Center + Half);
	}

	inline bool CanReuse(FVector2D Center, double ViewWidth, double CaptureWidth)
	{
		const double Ratio = ViewWidth / CaptureWidth;
		return Ratio >= .60 && (Center - FVector2D(.5)).GetAbsMax() + Ratio * .5 <= .49;
	}
}
