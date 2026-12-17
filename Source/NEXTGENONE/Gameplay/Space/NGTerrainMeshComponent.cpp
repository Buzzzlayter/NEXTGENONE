#include "Gameplay/Space/NGTerrainMeshComponent.h"

#include "Hash/Blake3.h"

UNGTerrainMeshComponent::UNGTerrainMeshComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UNGTerrainMeshComponent::GetMeshId(FString& OutMeshId)
{
	FBlake3 Hasher;
	for (int32 SectionIndex = 0; SectionIndex < GetNumSections(); ++SectionIndex)
	{
		const FProcMeshSection* Section = GetProcMeshSection(SectionIndex);
		if (!Section->bEnableCollision) continue;

		const int32 Header[] = {SectionIndex, Section->ProcVertexBuffer.Num(), Section->ProcIndexBuffer.Num()};
		Hasher.Update(Header, sizeof(Header));
		for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
		{
			const FVector3f Position(Vertex.Position);
			Hasher.Update(&Position, sizeof(Position));
			Hasher.Update(&Vertex.UV0, sizeof(Vertex.UV0));
		}
		if (!Section->ProcIndexBuffer.IsEmpty())
		{
			Hasher.Update(Section->ProcIndexBuffer.GetData(), uint64(Section->ProcIndexBuffer.Num()) * sizeof(uint32));
		}
	}
	OutMeshId = TEXT("NGTerrain_") + LexToString(Hasher.Finalize());
}
