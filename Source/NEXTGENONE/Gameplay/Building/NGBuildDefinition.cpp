#include "Gameplay/Building/NGBuildDefinition.h"
#include "Engine/StaticMesh.h"

bool UNGBuildDefinition::IsUsable() const
{
	if (Parts.IsEmpty() || Parts.Num() > 32) return false;
	for (const FNGBuildPart& Part : Parts)
	{
		if (!Part.Mesh || Part.Transform.ContainsNaN()
			|| Part.Transform.GetScale3D().GetMin() <= UE_KINDA_SMALL_NUMBER
			|| !Part.Transform.GetRotation().IsNormalized()
			|| Part.Mesh->GetBounds().BoxExtent.GetMin() <= UE_KINDA_SMALL_NUMBER) return false;
	}
	return true;
}

FBox UNGBuildDefinition::GetBounds() const
{
	FBox Bounds(ForceInit);
	for (const FNGBuildPart& Part : Parts)
		if (Part.Mesh) Bounds += Part.Mesh->GetBoundingBox().TransformBy(Part.Transform);
	return Bounds;
}
