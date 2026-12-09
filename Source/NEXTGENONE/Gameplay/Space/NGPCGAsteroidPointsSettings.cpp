#include "Gameplay/Space/NGPCGAsteroidPointsSettings.h"

#include "Data/PCGBasePointData.h"
#include "Gameplay/Space/NGAsteroidBeltLayout.h"
#include "Math/RandomStream.h"
#include "PCGContext.h"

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
			const double BaseMeshRadius = Settings->BaseMeshRadius;

			UPCGBasePointData* PointData = FPCGContext::NewPointData_AnyThread(Context);
			PointData->SetNumPoints(Count);
			PointData->SetPointPropertyValues<EPCGPointNativeProperties::Density>(1.f);
			int32 Index = 0;
			{
				auto Transforms = PointData->GetTransformValueRange();
				auto Seeds = PointData->GetSeedValueRange();
				TArray<FVector4> LargePlacedSpheres;
				auto CanPlace = [&](const FVector& Position, double Radius)
				{
					return !IntersectsSpheres(Position, Radius, Settings->AvoidSpheres)
						&& !IntersectsSpheres(Position, Radius, LargePlacedSpheres);
				};
				auto AddPoint = [&](const FVector& Position, const FVector& Scale)
				{
					const double Pitch = Random.FRandRange(0.0, 360.0);
					const double Yaw = Random.FRandRange(0.0, 360.0);
					const double Roll = Random.FRandRange(0.0, 360.0);
					Transforms[Index] = FTransform(FRotator(Pitch, Yaw, Roll), Position, Scale);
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
					LargePlacedSpheres.Emplace(Location.X, Location.Y, Location.Z, Radius * 1.15);
					const int32 DebrisCount = FMath::Min(Belt.SubClusterDebrisCount, Count - Index);
					for (int32 DebrisIndex = 0; DebrisIndex < DebrisCount; ++DebrisIndex)
					{
						const FVector Direction = Random.VRand();
						const double Distance = Radius * Random.FRandRange(1.45, 3.1);
						const FVector DebrisLocation = Location + Direction * Distance;
						const double DebrisScale = Belt.MinMeshScale * Random.FRandRange(0.8, 2.2);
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
