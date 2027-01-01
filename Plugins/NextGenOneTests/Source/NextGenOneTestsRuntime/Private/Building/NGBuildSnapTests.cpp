#include "Gameplay/Building/NGBuildSnapGeometry.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Gameplay/Building/NGBuildSnapAnchor.h"
#include "Gameplay/Building/NGBuiltStructure.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGBuildRotationAnchorTest, "NextGenOne.Building.Snap.RotationAnchor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGBuildRotationAnchorTest::RunTest(const FString& Parameters)
{
	struct FOption
	{
		TWeakObjectPtr<ANGBuiltStructure> Target;
		FVector Point;
		FVector Normal;
	};
	const auto Target = TWeakObjectPtr<ANGBuiltStructure>(GetMutableDefault<ANGBuiltStructure>());
	const FVector Corner(200., 300., 100.);
	const FVector Side = FVector::ForwardVector;
	const FNGBuildSnapAnchor Anchor{Target, Corner, Side, Corner, true};
	TArray<FOption> Options{
		{Target, Corner + FVector::RightVector * 100., Side},
		{Target, Corner, -Side},
		{nullptr, Corner, Side},
		{Target, Corner, Side}};
	TestTrue(TEXT("Small aim drift keeps anchor"), Anchor.Holds(Corner + Side));
	TestFalse(TEXT("Moving aim releases anchor"), Anchor.Holds(Corner + Side * 20.));
	TestEqual(TEXT("Reordered candidates retain fixed corner and face"), Anchor.FindMatch(Options, Options.Num()), 3);
	Options.Swap(0, 3);
	TestEqual(TEXT("A new rotation can rank the original corner first"), Anchor.FindMatch(Options, Options.Num()), 0);
	Options.RemoveAt(0);
	TestEqual(TEXT("No jump to a different face when blocked"), Anchor.FindMatch(Options, Options.Num()), INDEX_NONE);
	return true;
}

#include "Gameplay/Building/NGBuildDefinition.h"
#include "Gameplay/Building/NGBuildSurface.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGSetGroundTest, "NextGenOne.Building.Sets.Support",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGSetGroundTest::RunTest(const FString& Parameters)
{
	const auto* Set = LoadObject<UNGBuildDefinition>(nullptr, TEXT("/Game/Gameplay/Building/Sets/DA_Set_Habitat.DA_Set_Habitat"));
	if (!TestNotNull(TEXT("Habitat"), Set)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	AActor* Ground = World->SpawnActor<AActor>();
	auto* Surface = NewObject<UBoxComponent>(Ground);
	Ground->SetRootComponent(Surface);
	Surface->SetBoxExtent(FVector(3000., 3000., 50.));
	Surface->SetCollisionProfileName(TEXT("BlockAll"));
	Surface->RegisterComponent();
	const double Bottom = Set->GetBounds().Min.Z;
	for (const FVector& Up : {FVector::UpVector, FVector::RightVector})
	{
		const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Up);
		Ground->SetActorTransform(FTransform(Rotation, -Up * 50.));
		FTransform Pose(Rotation, Up * (300. - Bottom));
		TestTrue(TEXT("Support below shifted footprint"), NGBuildSurface::Settle(*Surface, *Set, Pose, 900., .75));
		TestTrue(TEXT("Base reaches ground along local gravity"), FMath::IsNearlyEqual((Pose.GetLocation() | Up) + Bottom, .75, .1));
		Pose.AddToTranslation(FVector::ForwardVector * 6000.);
		TestFalse(TEXT("Reject empty space beyond ledge"), NGBuildSurface::Settle(*Surface, *Set, Pose, 900., .75));
	}
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGOverviewSetsTest, "NextGenOne.Building.Sets.Overview",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNGOverviewSetsTest::RunTest(const FString& Parameters)
{
	const TMap<FString, int32> Sets{
		{TEXT("WallBay"), 3}, {TEXT("CornerBay"), 4}, {TEXT("BridgeBay"), 4}, {TEXT("DoorCorner"), 3},
		{TEXT("Habitat"), 66}, {TEXT("Station"), 101}, {TEXT("Hangar"), 111}, {TEXT("Outpost"), 51}};
	for (const auto& Entry : Sets)
	{
		const FString Path = FString::Printf(TEXT("/Game/Gameplay/Building/Sets/DA_Set_%s.DA_Set_%s"), *Entry.Key, *Entry.Key);
		const auto* Set = LoadObject<UNGBuildDefinition>(nullptr, *Path);
		if (!TestNotNull(Path, Set)) continue;
		TestEqual(Entry.Key + TEXT(" part count"), Set->Parts.Num(), Entry.Value);
		TestTrue(Entry.Key + TEXT(" usable"), Set->IsUsable());
		const FBox Bounds = Set->GetBounds();
		TestTrue(Entry.Key + TEXT(" has volume"), Bounds.IsValid && Bounds.GetSize().GetMin() > 0.);
	}
	return true;
}

namespace
{
	NGBuildSnap::FHull BuildTestWall()
	{
		const TArray<FVector> Corners{
			{-10, -140, -140}, {-10, 140, -140}, {-10, 140, 140}, {-10, -140, 140},
			{10, -140, -140}, {10, 140, -140}, {10, 140, 140}, {10, -140, 140}};
		return NGBuildSnap::FHull::FromPoints(Corners);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGBuildHullTest, "NextGenOne.Building.Snap.Prism",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNGBuildHullTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Points{
		{-100, -150, 0}, {-100, 150, 0}, {-100, 150, 100},
		{100, -150, 0}, {100, 150, 0}, {100, 150, 100},
		{100, 150, 100}, {0, 0, 20}};
	const auto Ramp = NGBuildSnap::FHull::FromPoints(Points);
	TestEqual(TEXT("No duplicate or internal vertices"), Ramp.Vertices.Num(), 6);
	TestEqual(TEXT("No diagonal edges on coplanar faces"), Ramp.Edges.Num(), 9);
	TestEqual(TEXT("Triangular prism retains its slope"), Ramp.Faces.Num(), 5);
	const FTransform Pose(FQuat(FVector::UpVector, UE_DOUBLE_PI / 6.), FVector(40, 50, 20), FVector(1., .5, 2.));
	const auto Placed = Ramp.Transformed(Pose);
	const FVector Expected = Pose.GetRotation().RotateVector(FVector(0, -4, 3).GetSafeNormal());
	TestTrue(TEXT("Nonuniform scale preserves outward normals"), Placed.Faces.ContainsByPredicate([&Expected](const auto& Face)
	{
		return Face.Normal.Equals(Expected, UE_KINDA_SMALL_NUMBER);
	}));
	TestTrue(TEXT("The support plane touches the actual slope"), FMath::IsNearlyEqual(
		Placed.Support(Expected), Pose.TransformPosition(Points[0]) | Expected, UE_KINDA_SMALL_NUMBER));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGBuildPairsTest, "NextGenOne.Building.Snap.Adjacency",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNGBuildPairsTest::RunTest(const FString& Parameters)
{
	const auto Wall = BuildTestWall();
	TArray<NGBuildSnap::FCandidate> Pairs;
	NGBuildSnap::GetPairs(Wall, Wall, nullptr, Pairs);
	TestEqual(TEXT("Six adjacent placements for fast construction"), Pairs.Num(), 6);
	for (int32 Tick : {0, 1, 6, 23})
	{
		const FQuat Rotation(FVector::UpVector, Tick * UE_DOUBLE_PI / 12.);
		const FVector Origin(12345., -9100., 1200.);
		const FTransform Frame(Rotation, Origin);
		const auto Fixed = Wall.Transformed(Frame);
		for (bool bDirect : {true, false})
		{
			const FVector Impact = bDirect ? FVector(-10., 117., 0.) : FVector(0., -163., -141.);
			const auto Moving = Wall.Transformed(FTransform(Rotation, Frame.TransformPosition(
				bDirect ? FVector(-20., 117., 0.) : FVector(0., -163., 0.))));
			const NGBuildSnap::FAim Aim{Frame.TransformPosition(Impact),
				bDirect ? -Rotation.GetForwardVector() : FVector::UpVector, Rotation.GetForwardVector(), FVector::UpVector, bDirect};
			Pairs.Reset();
			NGBuildSnap::GetPairs(Fixed, Moving, &Aim, Pairs);
			if (!TestTrue(TEXT("Finds wall and ground-adjacent matches"), !Pairs.IsEmpty())) return false;
			Pairs.Sort([](const auto& A, const auto& B) { return A.Score < B.Score; });
			const FVector NewCenter = Moving.Bounds.GetCenter() + Pairs[0].Offset;
			TestTrue(TEXT("Continues the row without gaps or rotation drift"),
				Frame.InverseTransformPosition(NewCenter).Equals(FVector(0., bDirect ? 280. : -280., 0.), .001));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGBuildEdgeTest, "NextGenOne.Building.Snap.Subdivision",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNGBuildEdgeTest::RunTest(const FString& Parameters)
{
	const auto Wall = BuildTestWall();
	const auto HalfWall = Wall.Transformed(FTransform(FQuat::Identity, FVector(-20., 70., 0.), FVector(1., .5, 1.)));
	const NGBuildSnap::FAim Aim{{-10., 70., 140.}, -FVector::ForwardVector, FVector::ForwardVector, FVector::UpVector, true};
	TArray<NGBuildSnap::FCandidate> Pairs;
	NGBuildSnap::GetPairs(Wall, HalfWall, &Aim, Pairs);
	TestTrue(TEXT("A half-size panel uses a matching subdivision of the long edge"),
		Pairs.ContainsByPredicate([](const auto& Pair)
		{
			return Pair.Point.Equals(FVector(-10., 70., 140.), .001) && Pair.Offset.IsNearlyZero(.001);
		}));
	const NGBuildSnap::FAim Corner{{-10., 140., 140.}, -FVector::ForwardVector, FVector::ForwardVector, FVector::UpVector, true};
	Pairs.Reset();
	NGBuildSnap::GetPairs(Wall, HalfWall, &Corner, Pairs);
	TestTrue(TEXT("Corner anchors match vertices"), Pairs.ContainsByPredicate([&Corner](const auto& Pair)
	{
		return Pair.Point.Equals(Corner.Point, .001) && Pair.Offset.IsNearlyZero(.001);
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGBuildSnapResponsivenessTest, "NextGenOne.Building.Snap.Responsiveness",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNGBuildSnapResponsivenessTest::RunTest(const FString& Parameters)
{
	const auto Wall = BuildTestWall();
	// 1. Nearby ground aim at 100 cm from side face still snaps cleanly to the adjacent slot
	{
		const auto Moving = Wall.Transformed(FTransform(FQuat::Identity, FVector(0., 240., 0.)));
		const NGBuildSnap::FAim Aim{{0., 240., -140.}, FVector::UpVector, FVector::ForwardVector, FVector::UpVector, false};
		TArray<NGBuildSnap::FCandidate> Pairs;
		NGBuildSnap::GetPairs(Wall, Moving, &Aim, Pairs);
		if (!TestTrue(TEXT("Nearby ground aim at 100 cm finds snap candidates"), !Pairs.IsEmpty())) return false;
		Pairs.Sort([](const auto& A, const auto& B) { return A.Score < B.Score; });
		const FVector NewCenter = Moving.Bounds.GetCenter() + Pairs[0].Offset;
		TestTrue(TEXT("Nearby ground aim snaps flush to the side face"),
			NewCenter.Equals(FVector(0., 280., 0.), .01));
	}

	// 2. Direct face aim near the inner face (75 cm from edge) prefers face snap over vertex/edge snaps
	{
		const auto Moving = Wall.Transformed(FTransform(FQuat::Identity, FVector(-20., 65., 65.)));
		const NGBuildSnap::FAim Aim{{-10., 65., 65.}, -FVector::ForwardVector, FVector::ForwardVector, FVector::UpVector, true};
		TArray<NGBuildSnap::FCandidate> Pairs;
		NGBuildSnap::GetPairs(Wall, Moving, &Aim, Pairs);
		if (!TestTrue(TEXT("Direct face aim finds snap candidates"), !Pairs.IsEmpty())) return false;
		Pairs.Sort([](const auto& A, const auto& B) { return A.Score < B.Score; });
		TestTrue(TEXT("Direct face snap wins over loose edge/vertex snaps"),
			Pairs[0].Normal.Equals(-FVector::ForwardVector, .01));
	}
	return true;
}

#endif
