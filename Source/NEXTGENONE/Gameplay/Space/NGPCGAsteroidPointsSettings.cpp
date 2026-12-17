#include "Gameplay/Space/NGPCGAsteroidPointsSettings.h"

#include "Data/PCGBasePointData.h"
#include "Engine/StaticMesh.h"
#include "Gameplay/Space/NGAsteroidBeltLayout.h"
#include "Math/RandomStream.h"
#include "MeshSelectors/PCGMeshSelectorWeighted.h"
#include "PCGContext.h"

bool UNGPCGAsteroidSelector::SelectMeshInstances(FPCGStaticMeshSpawnerContext& Context, const UPCGStaticMeshSpawnerSettings* Settings,
	const UPCGBasePointData* InPointData, TArray<FPCGMeshInstanceList>& OutMeshInstances, UPCGBasePointData* OutPointData) const
{
	if (!WeightedSelector)
	{
		return true;
	}
	if (!WeightedSelector->SelectMeshInstances(Context, Settings, InPointData, OutMeshInstances, OutPointData))
	{
		return false;
	}
	auto OutTransforms = OutPointData ? OutPointData->GetTransformValueRange() : FPCGPointTransform::ValueRange();
	for (FPCGMeshInstanceList& Batch : OutMeshInstances)
	{
		const UStaticMesh* Mesh = Batch.Descriptor.StaticMesh.Get();
		if (!Mesh || Batch.Instances.IsEmpty())
		{
			continue;
		}
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const double Normalization = FNGAsteroidBelt::ReferenceRadius / FMath::Max(Bounds.SphereRadius, UE_DOUBLE_SMALL_NUMBER);
		for (int32 Index = 0; Index < Batch.Instances.Num(); ++Index)
		{
			FTransform& Transform = Batch.Instances[Index];
			Transform.SetScale3D(Transform.GetScale3D() * Normalization);
			Transform.AddToTranslation(-Transform.TransformVector(Bounds.Origin));
			if (OutPointData && Batch.InstancesIndices[Index] < OutPointData->GetNumPoints())
			{
				OutTransforms[Batch.InstancesIndices[Index]] = Transform;
			}
		}
	}
	return true;
}

namespace
{
	bool IntersectsSpheres(const FVector& Position, double Radius, const TArray<FVector4>& Spheres)
	{
		for (const FVector4& Sphere : Spheres)
		{
			if (FVector::DistSquared(Position, FVector(Sphere.X, Sphere.Y, Sphere.Z)) < FMath::Square(Radius + Sphere.W))
			{
				return true;
			}
		}
		return false;
	}

	class FNGAsteroidPointsElement final : public IPCGElement
	{
		virtual bool ExecuteInternal(FPCGContext* Context) const override
		{
			const auto* Settings = Context->GetInputSettings<UNGPCGAsteroidPointsSettings>();
			check(Settings);
			const FNGAsteroidBelt& Belt = Settings->Belt;
			const int32 Count = FMath::Max(0, Belt.Count);
			const FNGAsteroidBeltLayout Layout(Belt, Settings->LayoutSeed);
			FRandomStream Random(Context->GetSeed());
			const float MaxScale = FMath::Max(Belt.MinMeshScale, Belt.MaxMeshScale);
			const float ScaleExponent = FMath::Max(0.5f, Belt.ScaleExponent);
			const float ScaleVariance = FMath::Clamp(Belt.NonUniformScaleVariance, 0.f, 0.5f);
			const double SystemScale = Settings->BeltTransform.GetScale3D().GetAbsMax();
			const double BaseMeshRadius = FNGAsteroidBelt::ReferenceRadius * SystemScale;
			const double CellSize = FMath::Max(1.0, Belt.MaxRockRadius() * SystemScale * 2.0);

			UPCGBasePointData* PointData = FPCGContext::NewPointData_AnyThread(Context);
			PointData->SetNumPoints(Count);
			PointData->SetPointPropertyValues<EPCGPointNativeProperties::Density>(1.f);
			int32 Index = 0;
			{
				auto Transforms = PointData->GetTransformValueRange();
				auto Seeds = PointData->GetSeedValueRange();
				TMap<FInt64Vector3, TArray<FVector4>> Occupied;
				auto CellAt = [CellSize](const FVector& Position)
				{
					return FInt64Vector3(FMath::FloorToInt(Position.X / CellSize), FMath::FloorToInt(Position.Y / CellSize),
						FMath::FloorToInt(Position.Z / CellSize));
				};
				auto CanPlace = [&](const FVector& Position, double Radius)
				{
					if (IntersectsSpheres(Position, Radius, Settings->AvoidSpheres))
					{
						return false;
					}
					const FInt64Vector3 Cell = CellAt(Position);
					for (int32 X = -1; X <= 1; ++X)
					{
						for (int32 Y = -1; Y <= 1; ++Y)
						{
							for (int32 Z = -1; Z <= 1; ++Z)
							{
								const auto* Nearby = Occupied.Find(Cell + FInt64Vector3(X, Y, Z));
								if (Nearby && IntersectsSpheres(Position, Radius, *Nearby))
								{
									return false;
								}
							}
						}
					}
					return true;
				};
				auto AddPoint = [&](const FVector& Position, const FVector& Scale)
				{
					const double Pitch = Random.FRandRange(0.0, 360.0);
					const double Yaw = Random.FRandRange(0.0, 360.0);
					const double Roll = Random.FRandRange(0.0, 360.0);
					Occupied.FindOrAdd(CellAt(Position)).Emplace(Position, Scale.GetMax() * BaseMeshRadius);
					Transforms[Index] = FTransform(FRotator(Pitch, Yaw, Roll), Position, Scale * SystemScale);
					Seeds[Index++] = static_cast<int32>(Random.GetUnsignedInt());
				};

				for (int64 Attempt = 0; Index < Count && Attempt < static_cast<int64>(Count) * 4; ++Attempt)
				{
					const float BaseScale = FMath::Lerp(Belt.MinMeshScale, MaxScale, FMath::Pow(Random.FRand(), ScaleExponent));
					const double ScaleX = BaseScale * Random.FRandRange(1.f - ScaleVariance, 1.f + ScaleVariance);
					const double ScaleY = BaseScale * Random.FRandRange(1.f - ScaleVariance, 1.f + ScaleVariance);
					const double ScaleZ = BaseScale * Random.FRandRange(1.f - ScaleVariance, 1.f + ScaleVariance);
					const FVector Scale(ScaleX, ScaleY, ScaleZ);
					const double Radius = Scale.GetMax() * BaseMeshRadius;
					const FVector Location = Settings->BeltTransform.TransformPosition(Layout.Sample(Random));
					if (!CanPlace(Location, Radius))
					{
						continue;
					}

					AddPoint(Location, Scale);
					if (BaseScale < Belt.LargeAsteroidScaleThreshold)
					{
						continue;
					}
					const int32 DebrisCount = FMath::Min(Belt.SubClusterDebrisCount, Count - Index);
					for (int32 DebrisIndex = 0; DebrisIndex < DebrisCount; ++DebrisIndex)
					{
						const FVector Direction = Random.VRand();
						const double Distance = Radius * Random.FRandRange(1.45, 3.1);
						const FVector DebrisLocation = Location + Direction * Distance;
						const FVector Local = Settings->BeltTransform.InverseTransformPosition(DebrisLocation);
						if (FMath::Abs(Local.Size2D() - Belt.Radius) > Belt.HalfWidth || FMath::Abs(Local.Z) > Belt.HalfThickness)
						{
							continue;
						}
						const double DebrisScale = FMath::Clamp(BaseScale * Random.FRandRange(0.025f, 0.18f), Belt.MinMeshScale, MaxScale);
						if (CanPlace(DebrisLocation, DebrisScale * BaseMeshRadius))
						{
							AddPoint(DebrisLocation, FVector(DebrisScale));
						}
					}
				}
			}
			if (Index != Count)
			{
				PointData->SetNumPoints(Index);
			}

			FPCGTaggedData& Output = Context->OutputData.TaggedData.Emplace_GetRef();
			Output.Pin = PCGPinConstants::DefaultOutputLabel;
			Output.Data = PointData;
			return true;
		}
	};
}

FPCGElementPtr UNGPCGAsteroidPointsSettings::CreateElement() const
{
	return MakeShared<FNGAsteroidPointsElement>();
}
