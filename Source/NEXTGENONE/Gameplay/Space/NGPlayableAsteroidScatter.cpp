#include "Gameplay/Space/NGPlayableAsteroidScatter.h"

#include "Engine/StaticMesh.h"
#include "Math/RandomStream.h"
#include "Math/RotationMatrix.h"

namespace
{
	struct FOutcropSite
	{
		FVector Position;
		FVector Up;
	};

	bool ProjectSite(const FNGPlayableAsteroidMesh& Surface, const FVector& Scale, const FVector& Ray, FOutcropSite& Site)
	{
		FVector LocalPoint, LocalNormal;
		if (!Surface.ProjectToSurface(Ray / Scale, LocalPoint, LocalNormal)) return false;
		Site.Position = LocalPoint * Scale;
		Site.Up = (LocalNormal / Scale).GetSafeNormal();
		const double DistanceFromStart = Site.Position.Size() * FMath::Acos(Site.Position.GetSafeNormal().Z);
		return DistanceFromStart > 10000.0 && Surface.IsClearOfRoute(Site.Position, 0.0);
	}

	bool IsMeshClearOfRoute(const FNGPlayableAsteroidMesh& Surface, const UStaticMesh& Asset, const FTransform& Transform)
	{
		const FBoxSphereBounds Bounds = Asset.GetBounds().TransformBy(Transform);
		const double DistanceFromStart = Bounds.Origin.Size() * FMath::Acos(Bounds.Origin.GetSafeNormal().Z);
		return DistanceFromStart > 10000.0 + Bounds.SphereRadius
			&& Surface.IsClearOfRoute(Bounds.Origin, Bounds.SphereRadius * 1.2);
	}

	int32 ChooseCliff(FRandomStream& Random, const TArray<UStaticMesh*>& Cliffs)
	{
		int32 Total = 0;
		for (int32 Index = 0; Index < Cliffs.Num(); ++Index)
		{
			if (Cliffs[Index])
			{
				Total += FMath::Max(1, 64 / (Index + 1));
			}
		}
		if (Total == 0)
		{
			return INDEX_NONE;
		}
		int32 Pick = Random.RandRange(1, Total);
		for (int32 Index = 0; Index < Cliffs.Num(); ++Index)
		{
			if (Cliffs[Index])
			{
				Pick -= FMath::Max(1, 64 / (Index + 1));
				if (Pick <= 0)
				{
					return Index;
				}
			}
		}
		return INDEX_NONE;
	}

	FTransform PlaceMesh(FRandomStream& Random, const UStaticMesh& Asset, const FOutcropSite& Site,
		const FVector& Heading, double Width, double Embed)
	{
		const FBoxSphereBounds Bounds = Asset.GetBounds();
		const double Largest = FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y);
		const double Size = Width / FMath::Max(1.0, 2.0 * Largest);
		const double Length = Size * Random.FRandRange(0.82, 1.15);
		const double Height = Size * Random.FRandRange(0.8, 1.25);
		const FVector Scale(Size, Length, Height);
		const FQuat Rotation = FRotationMatrix::MakeFromZX(Site.Up, Heading).ToQuat();
		FVector Base = Bounds.Origin;
		Base.Z -= Bounds.BoxExtent.Z * (1.0 - 2.0 * Embed);
		return FTransform(Rotation, Site.Position - Rotation.RotateVector(Base * Scale), Scale);
	}
}

void NGPlayableAsteroidScatter::Generate(const FNGPlayableAsteroidMesh& Surface, const FVector& ActorScale, int32 Seed, int32 ClusterCount,
	const TArray<UStaticMesh*>& Cliffs, const TArray<UStaticMesh*>& Rocks,
	const TArray<UStaticMesh*>& Minerals, TArray<TArray<FTransform>>& OutInstances)
{
	OutInstances.Reset();
	const int32 MineralStart = Cliffs.Num() + Rocks.Num();
	const int32 GravelStart = MineralStart + Minerals.Num();
	OutInstances.SetNum(GravelStart + Rocks.Num());
	if (ActorScale.GetAbsMin() < UE_KINDA_SMALL_NUMBER || Surface.Vertices.IsEmpty()) return;
	auto Scatter = [&](FRandomStream& Stream, const FVector& Axis, const TArray<UStaticMesh*>& Assets, int32 First,
		const FVector& Ray, double Size, double Embed)
	{
		if (Assets.IsEmpty()) return;
		const int32 Variant = Stream.RandRange(0, Assets.Num() - 1);
		UStaticMesh* Asset = Assets[Variant];
		FOutcropSite Foot;
		if (!Asset || !ProjectSite(Surface, ActorScale, Ray, Foot)) return;
		const FVector Heading = Axis.RotateAngleAxis(Stream.FRandRange(-180.0, 180.0), Foot.Up);
		const FTransform Transform = PlaceMesh(Stream, *Asset, Foot, Heading, Size, Embed);
		if (IsMeshClearOfRoute(Surface, *Asset, Transform)) OutInstances[First + Variant].Add(Transform);
	};
	FRandomStream Random(Seed ^ 0x37A5F1);
	TArray<FVector> Centers;
	const bool bHasCliffs = Cliffs.ContainsByPredicate([](const UStaticMesh* Asset) { return Asset != nullptr; });
	for (int32 Attempt = 0; bHasCliffs && Attempt < ClusterCount * 32 && Centers.Num() < ClusterCount; ++Attempt)
	{
		FOutcropSite Center;
		if (!ProjectSite(Surface, ActorScale, Random.VRand(), Center)) continue;
		const double Slope = 1.0 - Center.Up.Dot(Center.Position.GetSafeNormal());
		if (Slope < 0.045 || Random.FRand() > 0.72 * FMath::SmoothStep(0.045, 0.24, Slope)) continue;
		const double Separation = Random.FRandRange(6500.0, 10500.0);
		if (Centers.ContainsByPredicate([&Center, Separation](const FVector& Other)
			{ return FVector::DistSquared(Other, Center.Position) < FMath::Square(Separation); })) continue;
		bool bPlacedCliff = false;

		FVector Along = FVector::CrossProduct(Center.Up, Center.Position.GetSafeNormal()).GetSafeNormal();
		if (Along.IsNearlyZero()) Along = FRotationMatrix::MakeFromZ(Center.Up).GetUnitAxis(EAxis::X);
		Along = Along.RotateAngleAxis(Random.FRandRange(-25.0, 25.0), Center.Up);
		const FVector Downhill = FVector::CrossProduct(Center.Up, Along);
		const float Formation = Random.FRand();
		const int32 Pieces = Random.RandRange(3, Formation > 0.94f ? 6 : 4);
		const double Width = Random.FRandRange(400.0, 1300.0);
		const double Span = Width * Random.FRandRange(1.25, 2.0);
		const double Curvature = Random.FRandRange(-0.14, 0.14);
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			const int32 Cliff = ChooseCliff(Random, Cliffs);
			if (Cliff == INDEX_NONE) break;
			const double T = double(Piece) / (Pieces - 1) - 0.5;
			const double Side = Random.FRandRange(-0.15, 0.15);
			const FVector Ray = Center.Position + Along * (T * Span)
				+ Downhill * (Side * Width + Curvature * T * T * Width);
			FOutcropSite Site;
			if (!ProjectSite(Surface, ActorScale, Ray, Site)) continue;
			const double Core = 0.34 + 0.66 * FMath::Pow(FMath::Max(0.0, 1.0 - FMath::Abs(T) * 1.55), 0.65);
			const double Size = FMath::Clamp(Width * Core * Random.FRandRange(0.72, 1.35), 400.0, 1300.0);
			const FVector Heading = Along.RotateAngleAxis(Random.FRandRange(-18.0, 18.0) - 90.0, Site.Up);
			const FTransform CliffTransform = PlaceMesh(Random, *Cliffs[Cliff], Site, Heading, Size, 0.36);
			if (!IsMeshClearOfRoute(Surface, *Cliffs[Cliff], CliffTransform)) continue;
			OutInstances[Cliff].Add(CliffTransform);
			bPlacedCliff = true;

			const int32 Count = Rocks.IsEmpty() ? 0 : Random.RandRange(0, 2);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 Rock = Random.RandRange(0, Rocks.Num() - 1);
				if (!Rocks[Rock]) continue;
				const double Offset = Random.FRandRange(0.37, 0.96);
				const double Drift = Random.FRandRange(-0.28, 0.28);
				FOutcropSite Foot;
				if (!ProjectSite(Surface, ActorScale, Ray + (Downhill * Offset + Along * Drift) * Size, Foot)) continue;
				const double Diameter = Random.FRandRange(18.0, 180.0);
				const FVector Axis = Along.RotateAngleAxis(Random.FRandRange(-180.0, 180.0), Foot.Up);
				const FTransform RockTransform = PlaceMesh(Random, *Rocks[Rock], Foot, Axis, Diameter, 0.19);
				if (!IsMeshClearOfRoute(Surface, *Rocks[Rock], RockTransform)) continue;
				OutInstances[Cliffs.Num() + Rock].Add(RockTransform);
			}
		}
		if (!bPlacedCliff) continue;
		Centers.Add(Center.Position);
		if (Formation < 0.32f)
		{
			const FVector Vein = Center.Position + Along * (Span * 0.53) + Downhill * (Width * 0.32);
			const int32 MineralCount = Random.RandRange(2, 4);
			for (int32 Index = 0; Index < MineralCount; ++Index)
			{
				const FVector Ray = Vein + Along * (Index * 98.0) + Downhill * Random.FRandRange(-50.0, 50.0);
				Scatter(Random, Along, Minerals, MineralStart, Ray, Random.FRandRange(78.0, 195.0), 0.29);
			}
		}
		const int32 TrailPieces = Random.RandRange(10, 24);
		for (int32 Index = 0; Index < TrailPieces; ++Index)
		{
			const double T = Random.FRand();
			const double Spread = Span * Random.FRandRange(-0.55, 0.55);
			const FVector Ray = Center.Position + Along * Spread + Downhill * (Width * 0.5 + T * 1800.0);
			const double Size = Random.FRandRange(25.0, 115.0) * (1.0 - 0.65 * T);
			Scatter(Random, Along, Rocks, Size < 40.0 ? GravelStart : Cliffs.Num(), Ray, Size, 0.27);
		}
	}

	FRandomStream FieldRandom(Seed ^ 0x327B19);
	const double Phase = FieldRandom.FRandRange(0.0, 2.0 * UE_DOUBLE_PI);
	const int32 PatchCount = FMath::Min(1200, ClusterCount * 12);
	for (int32 Patch = 0; Patch < PatchCount; ++Patch)
	{
		const double Z = 1.0 - 2.0 * (Patch + 0.5) / PatchCount;
		const double Angle = Phase + Patch * 2.399963229728653;
		const double Radius = FMath::Sqrt(1.0 - Z * Z);
		const FVector Direction(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), Z);
		const FVector Jitter = FieldRandom.VRand() * (1.25 / FMath::Sqrt(double(PatchCount)));
		FOutcropSite Site;
		if (!ProjectSite(Surface, ActorScale, Direction + Jitter, Site)) continue;

		const FVector Radial = Site.Position.GetSafeNormal();
		const double Slope = 1.0 - Site.Up.Dot(Radial);
		const double Field = FMath::PerlinNoise3D(Radial * 4.5 + FVector(Phase, 3.2, 8.1));
		const double Density = FMath::SmoothStep(-0.5, 0.45, Field);
		const FVector FallLine = FVector::VectorPlaneProject(-Radial, Site.Up).GetSafeNormal();
		const FVector Axis = Slope > 0.008 ? FallLine : FRotationMatrix::MakeFromZ(Site.Up).GetUnitAxis(EAxis::X).RotateAngleAxis(FieldRandom.FRandRange(0.0, 360.0), Site.Up);
		const FVector Side = FVector::CrossProduct(Site.Up, Axis);
		const double Length = FieldRandom.FRandRange(450.0, 1650.0);
		const double Width = Length * FieldRandom.FRandRange(0.18, 0.68);
		const bool bVein = Slope > 0.01 && FieldRandom.FRand() < 0.16f;
		const int32 RockCount = FMath::RoundToInt(4.0 + Density * FieldRandom.FRandRange(12.0, 28.0));
		const int32 VeinCount = bVein ? FieldRandom.RandRange(3, 6) : 0;
		for (int32 Index = 0; Index < VeinCount; ++Index)
		{
			const FVector Ray = Site.Position + Side * (Index * 119.0) + Axis * FieldRandom.FRandRange(-70.0, 70.0);
			Scatter(FieldRandom, Axis, Minerals, MineralStart, Ray, FieldRandom.FRandRange(65.0, 165.0), 0.31);
		}
		for (int32 Index = 0; Index < RockCount; ++Index)
		{
			const double Along = FieldRandom.FRandRange(-1.0, 1.0);
			const double Across = FieldRandom.FRandRange(-1.0, 1.0);
			const FVector Ray = Site.Position + Axis * (Along * Length) + Side * (Across * Width);
			const bool bBoulder = Index == 0 && Density > 0.32;
			const double Size = bBoulder ? FieldRandom.FRandRange(65.0, 165.0) : FieldRandom.FRandRange(12.0, 39.0);
			Scatter(FieldRandom, Axis, Rocks, bBoulder ? Cliffs.Num() : GravelStart, Ray, Size, 0.24);
		}
	}
}
