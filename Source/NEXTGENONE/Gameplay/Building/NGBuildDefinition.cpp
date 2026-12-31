#include "Gameplay/Building/NGBuildDefinition.h"
#include "Engine/StaticMesh.h"

UStaticMesh* FNGBuildPart::ResolveMesh() const
{
	return Mesh ? Mesh.Get() : StreamedMesh.LoadSynchronous();
}

bool UNGBuildDefinition::IsUsable() const
{
	if (Parts.IsEmpty() || Parts.Num() > 32) return false;
	for (const FNGBuildPart& Part : Parts)
	{
		if ((!Part.Mesh && Part.StreamedMesh.IsNull()) || Part.Transform.ContainsNaN()
			|| Part.Transform.GetScale3D().GetMin() <= UE_KINDA_SMALL_NUMBER
			|| !Part.Transform.GetRotation().IsNormalized()) return false;
	}
	return true;
}

FBox UNGBuildDefinition::GetBounds() const
{
	FBox Bounds(ForceInit);
	for (const FNGBuildPart& Part : Parts)
	{
		const auto* Mesh = Part.ResolveMesh();
		if (!Mesh || Mesh->GetBounds().BoxExtent.GetMin() <= UE_KINDA_SMALL_NUMBER) return FBox(ForceInit);
		Bounds += Mesh->GetBoundingBox().TransformBy(Part.Transform);
	}
	return Bounds;
}
