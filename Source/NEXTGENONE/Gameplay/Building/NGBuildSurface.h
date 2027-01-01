#pragma once

#include "Gameplay/Building/NGBuildDefinition.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMesh.h"

namespace NGBuildSurface
{
	inline bool Settle(UPrimitiveComponent& Surface, const UNGBuildDefinition& Definition,
		FTransform& Pose, double Range, double Clearance)
	{
		const FVector Up = Pose.GetUnitAxis(EAxis::Z);
		double Lift = -Range;
		bool bSupported = false;
		for (const FNGBuildPart& Part : Definition.Parts)
		{
			const UStaticMesh* Mesh = Part.ResolveMesh();
			if (!Mesh) return false;
			const FTransform Frame = Part.Transform * Pose;
			const FBox Box = Mesh->GetBoundingBox();
			const FVector Center = Frame.TransformPosition(Box.GetCenter());
			const FVector Extent = Box.GetExtent() * Frame.GetScale3D().GetAbs();
			FHitResult Hit;
			if (!Surface.SweepComponent(Hit, Center + Up * Range, Center + Up * Lift,
				Frame.GetRotation(), FCollisionShape::MakeBox(Extent))) continue;
			if (Hit.bStartPenetrating) return false;
			const double Height = Range - Hit.Distance;
			if (Height <= Lift && bSupported) continue;
			Lift = Height;
			bSupported = (Hit.ImpactNormal | Up) >= .5;
		}
		if (!bSupported) return false;
		Pose.AddToTranslation(Up * (Lift + Clearance));
		return true;
	}
}
