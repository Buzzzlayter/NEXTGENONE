#include "Gameplay/Building/NGFastBuilding.h"
#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuiltStructure.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

FNGBuildPlacement NGFastBuilding::Find(const APawn& Pawn, const UNGBuildDefinition& Definition,
	const ANGBuiltStructure* Anchor, const FNGBuildView& View)
{
	FNGBuildPlacement Result;
	if (!IsValid(Anchor) || Anchor->GetDefinition() != &Definition || Anchor->GetWorld() != Pawn.GetWorld()) return Result;
	const FBox Bounds = Definition.GetBounds();
	if (!Bounds.IsValid) return Result;
	const FVector Center = Anchor->GetActorTransform().TransformPosition(Bounds.GetCenter());
	const FVector CameraToAnchor = Center - View.Origin;
	const double AnchorDistance = CameraToAnchor.Dot(View.Direction);
	if (AnchorDistance <= 0. || AnchorDistance > 2100.) return Result;
	TArray<FTransform> Neighbors;
	FNGBuildPlacement::GetNeighbors(*Anchor, Neighbors);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildChain), false, &Pawn);
	FHitResult Hit;
	Pawn.GetWorld()->LineTraceSingleByChannel(Hit, View.Origin, View.Origin + View.Direction * 2100., ECC_Visibility, Query);
	double BestScore = TNumericLimits<double>::Max();
	for (const FTransform& Next : Neighbors)
	{
		const FVector Point = Next.TransformPosition(Bounds.GetCenter());
		const FVector Step = Point - Center;
		const double Length = Step.Size();
		const double Depth = (Point - View.Origin).Dot(View.Direction);
		if (Length < 1. || Depth <= 0. || Depth > 2100. || FVector::DistSquared(Pawn.GetActorLocation(), Point) > FMath::Square(900.)) continue;
		if (Hit.GetActor() == Anchor && Hit.Distance < Depth) continue;
		const FVector Axis = Step / Length;
		const double Along = Axis.Dot(View.Direction);
		const double SinSquared = 1. - Along * Along;
		if (SinSquared < .01) continue;
		const FVector CursorOffset = View.Direction * AnchorDistance - CameraToAnchor;
		const double Progress = CursorOffset.Dot(Axis) / SinSquared;
		if (Progress < .5 * Length || Progress > 900.) continue;
		const FVector Lateral = CursorOffset - (Axis - Along * View.Direction) * Progress;
		const double Tolerance = FMath::Clamp(Length * .38, 12., 100.);
		if (Lateral.SizeSquared() > FMath::Square(Tolerance)) continue;
		const double Score = Lateral.SizeSquared() + .025 * FMath::Square(Progress - Length);
		if (Score >= BestScore) continue;
		if (Pawn.GetWorld()->LineTraceTestByChannel(Pawn.GetPawnViewLocation(), Point, ECC_Visibility, Query)) continue;
		if (!FNGBuildPlacement::IsClear(Pawn, Definition, Next)) continue;
		BestScore = Score;
		Result.Transform = Next;
		Result.bHasTarget = Result.bSnapped = Result.bCanPlace = true;
		Result.SnapPoint = Center + Step * .5;
		Result.SnapNormal = Axis;
	}
	return Result;
}
