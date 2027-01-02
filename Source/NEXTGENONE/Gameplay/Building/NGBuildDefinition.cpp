#include "Gameplay/Building/NGBuildDefinition.h"
#include "Engine/StaticMeshSocket.h"

bool UNGBuildDefinition::IsUsable() const
{
	if (Parts.IsEmpty() || Parts.Num() > 128) return false;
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

FText UNGBuildDefinition::FormatCostText() const
{
	if (BuildCost.IsEmpty()) return FText::GetEmpty();
	TArray<FString> Items;
	Items.Reserve(BuildCost.Num());
	for (const FNGBuildCostEntry& Entry : BuildCost)
	{
		if (!Entry.ItemClass || Entry.Count <= 0) continue;
		const UNGInventoryItemDefinition* DefaultItem = Entry.ItemClass->GetDefaultObject<UNGInventoryItemDefinition>();
		const FString Name = DefaultItem && !DefaultItem->DisplayName.IsEmpty()
			? DefaultItem->DisplayName.ToString()
			: Entry.ItemClass->GetName();
		Items.Add(FString::Printf(TEXT("%s x%d"), *Name, Entry.Count));
	}
	return FText::FromString(FString::Join(Items, TEXT(", ")));
}

namespace
{
	ENGBuildPortKind ParsePortKind(const FString& Label)
	{
		if (Label.Contains(TEXT("Door"))) return ENGBuildPortKind::DoorSlot;
		if (Label.Contains(TEXT("Window")) || Label.Contains(TEXT("Wall")) || Label.Contains(TEXT("Vent"))) return ENGBuildPortKind::WallSlot;
		if (Label.Contains(TEXT("Floor")) || Label.Contains(TEXT("Edge")) || Label.Contains(TEXT("Platform"))) return ENGBuildPortKind::FloorEdge;
		if (Label.Contains(TEXT("Vert")) || Label.Contains(TEXT("Top")) || Label.Contains(TEXT("Bottom")) || Label.Contains(TEXT("Roof"))) return ENGBuildPortKind::Vertical;
		if (Label.Contains(TEXT("Corridor")) || Label.Contains(TEXT("Hall")) || Label.Contains(TEXT("Bridge"))) return ENGBuildPortKind::Corridor;
		return ENGBuildPortKind::Any;
	}
}

void UNGBuildDefinition::GetEffectivePorts(TArray<FNGBuildPort>& OutPorts) const
{
	OutPorts = Ports;
	for (const FNGBuildPart& Part : Parts)
	{
		const UStaticMesh* StaticMesh = Part.ResolveMesh();
		if (!StaticMesh) continue;
		for (const UStaticMeshSocket* Socket : StaticMesh->Sockets)
		{
			if (!Socket) continue;
			const FString NameStr = Socket->SocketName.ToString();
			const FString TagStr = Socket->Tag;
			const bool bIsSlot = NameStr.StartsWith(TEXT("Slot_")) || TagStr.StartsWith(TEXT("Slot_"));
			const bool bIsPort = NameStr.StartsWith(TEXT("Port_")) || TagStr.StartsWith(TEXT("Port_"));
			if (!bIsSlot && !bIsPort) continue;

			const FTransform SocketLocal(Socket->RelativeRotation.Quaternion(), Socket->RelativeLocation);
			const FTransform DefLocal = SocketLocal * Part.Transform;
			FNGBuildPort Port;
			Port.Name = Socket->SocketName;
			Port.Location = DefLocal.GetLocation();
			Port.Rotation = DefLocal.GetRotation().Rotator();
			Port.bIsAttachmentSlot = bIsSlot;
			Port.Kind = ParsePortKind(!TagStr.IsEmpty() ? TagStr : NameStr);
			OutPorts.Add(Port);
		}
	}
}

bool UNGBuildDefinition::ArePortsCompatible(ENGBuildPortKind A, ENGBuildPortKind B)
{
	return A == ENGBuildPortKind::Any || B == ENGBuildPortKind::Any || A == B;
}
