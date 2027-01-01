#include "Gameplay/Building/NGBuildSnapGeometry.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Gameplay/Building/NGBuildSnapSelection.h"
#include "Gameplay/Building/NGBuildSnapAnchor.h"
#include "Gameplay/Building/NGBuiltStructure.h"

namespace
{
	struct FTestSnapOption
	{
		FTransform Transform;
		double Score;
		FVector Point = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGSnapOrderTest, "NextGenOne.Building.Snap.EqualScorePermutation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGSnapOrderTest::RunTest(const FString& Parameters)
{
	const FTransform A(FVector(-50., 0., 0.));
	const FTransform B(FVector(50., 0., 0.));
	for (double Delta : {0., .00001, -.00001})
	{
		TArray<FTestSnapOption> Options{{B, 45.}, {A, 50. + Delta}, {B, 50.}};
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			Options.StableSort([](const FTestSnapOption& Left, const FTestSnapOption& Right)
			{
				return NGBuildSnap::RankBefore(Left, Right, [](const auto&, const auto&) { return false; });
			});
			TestTrue(TEXT("Lower scores win"), Options[0].Score == 45.);
			TestTrue(TEXT("Equal and near-equal scores use geometry"), Options[1].Transform.Equals(A));
			Options.Swap(1, 2);
		}
	}
	const FQuat HalfTurn(0., 0., 1., 0.);
	TestTrue(TEXT("Equivalent rotations have one key"),
		NGBuildSnap::GeometryKey(FTransform(HalfTurn)) == NGBuildSnap::GeometryKey(FTransform(HalfTurn * -1.)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGSnapServerSelectionTest, "NextGenOne.Building.Snap.ServerCandidateReorder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGSnapServerSelectionTest::RunTest(const FString& Parameters)
{
	const FTransform A(FVector(-50., 0., 0.));
	const FTransform B(FVector(50., 0., 0.));
	TArray<FTestSnapOption> Valid{{B, 10.}, {A, 11.}};
	TestEqual(TEXT("Stale index resolves to requested option"), NGBuildSnap::FindExpected(Valid, 0, A), 1);
	TestEqual(TEXT("Shrunken pool can still match"), NGBuildSnap::FindExpected(Valid, 15, B), 0);
	TestEqual(TEXT("No arbitrary placement"), NGBuildSnap::FindExpected(Valid, 0, FTransform::Identity), INDEX_NONE);
	const FTransform Rotated(FQuat(FVector::UpVector, .1), A.GetLocation());
	TestEqual(TEXT("Wrong rotation rejected"), NGBuildSnap::FindExpected(Valid, 1, Rotated), INDEX_NONE);
	Valid.RemoveAt(1);
	TestEqual(TEXT("Blocked candidate rejected"), NGBuildSnap::FindExpected(Valid, 0, A), INDEX_NONE);
	while (Valid.Num() < 16) Valid.Add(FTestSnapOption{B, 10.});
	Valid.Add(FTestSnapOption{A, 11.});
	TestEqual(TEXT("Hidden options cannot be selected"), NGBuildSnap::FindExpected(Valid, 0, A), INDEX_NONE);
	return true;
}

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
#include "Gameplay/Building/NGBuildPlacement.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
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
		const FBox Bounds = Set->GetBounds();
		const FVector Foot(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bottom);
		const FVector Forward = Rotation.GetAxisX();
		const FVector Player = Up * 90.;
		const double Limit = Bounds.GetExtent().X + 50.;
		for (const double Distance : {Limit - 100., Limit, Limit + 300.})
		{
			const FTransform Aimed = NGBuildSurface::AimAssembly(Bounds, Rotation, Forward * Distance, Player, 50.);
			TestTrue(TEXT("Center follows aim beyond player clearance"),
				Aimed.TransformPosition(Foot).Equals(Forward * FMath::Max(Distance, Limit), .01));
		}
		Ground->SetActorTransform(FTransform(Rotation, -Up * 50.));
		FTransform Pose(Rotation, Up * (300. - Bottom));
		TestTrue(TEXT("Support below shifted footprint"), NGBuildSurface::Settle(*Surface, *Set, Pose, 900., .75));
		TestTrue(TEXT("Base reaches ground along local gravity"), FMath::IsNearlyEqual((Pose.GetLocation() | Up) + Bottom, .75, .1));
		const FQuat Slope = Rotation * FQuat(FVector::RightVector, FMath::DegreesToRadians(12.));
		Ground->SetActorTransform(FTransform(Slope, -Slope.GetAxisZ() * 50.));
		Pose = NGBuildSurface::AimAssembly(Bounds, Rotation, FVector::ZeroVector, -Forward * (Limit + 50.), 50.);
		TestTrue(TEXT("Habitat settles on slope"), NGBuildSurface::Settle(*Surface, *Set, Pose, 2600., .75));
		TestTrue(TEXT("Slope keeps assembly level"), Pose.GetUnitAxis(EAxis::Z).Equals(Up, .001));
		TestTrue(TEXT("Settlement preserves aim"), FVector::VectorPlaneProject(Pose.TransformPosition(Foot), Up).IsNearlyZero(.01));
		Pose.AddToTranslation(FVector::ForwardVector * 6000.);
		TestFalse(TEXT("Reject empty space beyond ledge"), NGBuildSurface::Settle(*Surface, *Set, Pose, 900., .75));
	}
	AddInfo(TEXT("Habitat aim and 12-degree slope checks executed for both gravity axes"));
	const auto* Deck = LoadObject<UNGBuildDefinition>(nullptr, TEXT("/Game/Gameplay/Building/DA_Build_Platform.DA_Build_Platform"));
	if (TestNotNull(TEXT("Platform"), Deck) && TestEqual(TEXT("Deck and two rails"), Deck->Parts.Num(), 3))
	{
		TestTrue(TEXT("Deck uses floor edge snapping"), Deck->IsFloorPanel());
		if (Deck->bGenerateSupportLegs)
			TestNotNull(TEXT("Deck supports have a mesh"), Deck->SupportLegMesh.LoadSynchronous());
		const FBox Bounds = Deck->GetBounds();
		auto* Support = NewObject<UStaticMeshComponent>(Ground);
		Support->SetCollisionProfileName(TEXT("BlockAll"));
		const FCollisionShape Probe = FCollisionShape::MakeBox(Bounds.GetExtent() * FVector(.95, .95, .85));
		FCollisionQueryParams RailQuery;
		RailQuery.AddIgnoredComponent(Surface);
		const auto HitsRail = [&](const FVector& Center, const FQuat& Orientation)
		{
			return World->OverlapAnyTestByObjectType(Center, Orientation,
				FCollisionObjectQueryParams(ECC_WorldStatic), Probe, RailQuery);
		};
		for (int32 Index = 1; Index < Deck->Parts.Num(); ++Index)
		{
			const FNGBuildPart& Rail = Deck->Parts[Index];
			UStaticMesh* Mesh = Rail.ResolveMesh();
			if (!TestNotNull(TEXT("Rail mesh"), Mesh)) continue;
			Support->SetStaticMesh(Mesh);
			Support->RegisterComponent();
			const FBox RailBox = Mesh->GetBoundingBox().TransformBy(Rail.Transform);
			TestTrue(TEXT("Horizontal rail below deck"), RailBox.GetSize().Y > 10. * RailBox.GetSize().Z
				&& RailBox.GetCenter().Z < Bounds.GetCenter().Z);
			for (const double Yaw : {0., 45., 90.})
			{
				const FQuat Rotation = FRotator(3., Yaw, -2.).Quaternion();
				const FTransform Frame(Rotation, -Rotation.RotateVector(Bounds.GetCenter()));
				Support->SetWorldTransform(Rail.Transform * Frame);
				TestTrue(TEXT("Probe detects rail"), HitsRail(Frame.TransformPosition(RailBox.GetCenter()), Rotation));
				for (const FVector Offset : {FVector(Bounds.GetSize().X, 0., 0.), FVector(0., Bounds.GetSize().Y, 0.)})
				{
					for (const double Side : {-1., 1.})
						TestFalse(TEXT("Rail leaves adjacent deck clear"), HitsRail(Rotation.RotateVector(Offset * Side), Rotation));
				}
			}
			Support->UnregisterComponent();
		}
		const FQuat Slope(FVector::RightVector, FMath::DegreesToRadians(12.));
		Ground->SetActorTransform(FTransform(Slope, -Slope.GetAxisZ() * 50.));
		FTransform DeckPose(FQuat::Identity, -Bounds.GetCenter());
		TestTrue(TEXT("Deck with rails settles on slope"), NGBuildSurface::Settle(*Surface, *Deck, DeckPose, 900., .75));
		AddInfo(TEXT("Checked horizontal rails on slope and all four edges at 0, 45 and 90 degrees"));
	}
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGOverviewSetsTest, "NextGenOne.Building.Sets.Overview",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNGOverviewSetsTest::RunTest(const FString& Parameters)
{
	auto* Definition = NewObject<UNGBuildDefinition>();
	for (const auto Mode : {ENGBuildPlacementMode::Auto, ENGBuildPlacementMode::GridModule})
	{
		Definition->PlacementMode = Mode;
		TestTrue(TEXT("Blocks allow switching"), Definition->CanToggleSnap());
		TestTrue(TEXT("Blocks snap when enabled"), Definition->UsesSnap(true));
		TestFalse(TEXT("Blocks allow free placement"), Definition->UsesSnap(false));
	}
	Definition->PlacementMode = ENGBuildPlacementMode::SurfaceProp;
	TestFalse(TEXT("Decor cannot toggle snap"), Definition->CanToggleSnap());
	TestFalse(TEXT("Decor ignores enabled snap"), Definition->UsesSnap(true));
	TestFalse(TEXT("Decor stays free"), Definition->UsesSnap(false));
	Definition->PlacementMode = ENGBuildPlacementMode::SlotAttachment;
	TestFalse(TEXT("Attachments cannot toggle snap"), Definition->CanToggleSnap());
	TestTrue(TEXT("Attachments require slots"), Definition->UsesSnap(true));
	TestTrue(TEXT("Attachments ignore disabled snap"), Definition->UsesSnap(false));
	AddInfo(TEXT("Checked snap settings for all four placement modes"));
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
	FNGBuildPlacement Placement;
	Placement.bSnapped = true;
	Placement.Transform = FTransform(FRotator(0., 90., 0.), FVector(280., 0., 0.));
	const FTransform Start = FTransform::Identity;
	const FTransform Step = Placement.PreviewPose(Start, true, 18.f, 1.f / 60.f);
	TestTrue(TEXT("Adjacent snap interpolates position"), Step.GetLocation().X > 0. && Step.GetLocation().X < 280.);
	TestTrue(TEXT("Snap interpolates yaw"), Step.Rotator().Yaw > 0. && Step.Rotator().Yaw < 90.);
	TestTrue(TEXT("Input refresh preserves pose"), Placement.PreviewPose(Step, true, 18.f, 0.f).Equals(Step));
	TestTrue(TEXT("First frame starts at target"), Placement.PreviewPose(Start, false, 18.f, 0.f).Equals(Placement.Transform));
	Placement.bSnapped = false;
	TestTrue(TEXT("Free and snapped preview use same smoothing"), Placement.PreviewPose(Start, true, 18.f, 1.f / 60.f).Equals(Step));
	AddInfo(TEXT("Checked preview interpolation for adjacent snapped and free placements"));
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

#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Character.h"
#include "Gameplay/Building/NGBuildPlacement.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGDeckEdgeTest, "NextGenOne.Building.Snap.DeckEdges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGDeckEdgeTest::RunTest(const FString& Parameters)
{
	const auto* Deck = LoadObject<UNGBuildDefinition>(nullptr, TEXT("/Game/Gameplay/Building/DA_Build_Platform.DA_Build_Platform"));
	if (!TestNotNull(TEXT("Deck"), Deck)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	World->InitializeActorsForPlay(FURL());
	auto* Builder = World->SpawnActor<APlayerState>();
	auto* Anchor = World->SpawnActor<ANGBuiltStructure>();
	auto* Pawn = World->SpawnActor<ACharacter>(FVector(0., 0., 300.), FRotator::ZeroRotator);
	if (Builder && Anchor && Pawn)
	{
		Anchor->Initialize(*Deck, *Builder);
		Anchor->ProcessEvent(Anchor->FindFunctionChecked(TEXT("RebuildMeshes")), nullptr);
		Anchor->AttachSupports(nullptr);
		const FBox Bounds = Deck->GetBounds();
		auto* Ground = World->SpawnActor<AActor>();
		auto* Surface = NewObject<UBoxComponent>(Ground);
		Ground->SetRootComponent(Surface);
		Surface->SetBoxExtent(FVector(1000., 1000., 50.));
		Surface->SetCollisionProfileName(TEXT("BlockAll"));
		Surface->SetWorldLocation(FVector::UpVector * (Bounds.GetCenter().Z - 50.));
		Surface->RegisterComponent();
		for (const FVector Axis : {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector})
		{
			const FVector Aim = Bounds.GetCenter() + Axis * Bounds.GetExtent() * .8 + FVector::UpVector * Bounds.GetExtent().Z;
			const FVector Eyes = Pawn->GetPawnViewLocation();
			const FNGBuildView View{Eyes, (Aim - Eyes).GetSafeNormal()};
			const auto Pick = FNGBuildPlacement::Find(*Pawn, *Deck, 0, 0, &View);
			TestTrue(TEXT("Deck snaps over half-buried rails"), Pick.bSnapped && Pick.bCanPlace && Pick.Target == Anchor);
			const FNGBuildView ServerView{Eyes, View.Direction, nullptr, &Pick.Transform};
			const auto Replay = FNGBuildPlacement::Find(*Pawn, *Deck, 0, 15, &ServerView);
			TestTrue(TEXT("Replay with stale index recovers preview"), Replay.bCanPlace && Replay.Transform.Equals(Pick.Transform));
			const FTransform Remote(FVector(100000., 0., 0.));
			const FNGBuildView InvalidView{Eyes, View.Direction, nullptr, &Remote};
			TestFalse(TEXT("Unknown snap rejected"), FNGBuildPlacement::Find(*Pawn, *Deck, 0, 0, &InvalidView).bCanPlace);
			TestTrue(TEXT("Adjacent deck stays level on aimed side"), Pick.Transform.TransformPosition(Bounds.GetCenter())
				.Equals(Bounds.GetCenter() + Axis * Bounds.GetSize(), 2.));
		}
	}
	else AddError(TEXT("Could not spawn deck fixture"));
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGBuildMovementBaseTest, "NextGenOne.Building.Network.MovementBase",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGBuildMovementBaseTest::RunTest(const FString& Parameters)
{
	const auto* Set = LoadObject<UNGBuildDefinition>(nullptr, TEXT("/Game/Gameplay/Building/Sets/DA_Set_WallBay.DA_Set_WallBay"));
	if (!TestNotNull(TEXT("Buildable set"), Set)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	World->InitializeActorsForPlay(FURL());
	auto* Builder = World->SpawnActor<APlayerState>();
	auto* Structure = World->SpawnActor<ANGBuiltStructure>();
	if (TestNotNull(TEXT("Builder"), Builder) && TestNotNull(TEXT("Structure"), Structure))
	{
		Structure->Initialize(*Set, *Builder);
		UFunction* Notify = Structure->FindFunctionChecked(TEXT("RebuildMeshes"));
		Structure->ProcessEvent(Notify, nullptr);
		TInlineComponentArray<UStaticMeshComponent*> Components(Structure);
		TestTrue(TEXT("Every part has a movement base"), Components.Num() >= Set->Parts.Num());
		Structure->ProcessEvent(Notify, nullptr);
		for (auto* Part : Components)
		{
			TestTrue(TEXT("Base identity survives repeated initialization"), IsValid(Part) && Part->IsRegistered());
			TestTrue(TEXT("Movement base is addressable by name"), Part->IsNameStableForNetworking());
		}
		for (int32 Index = 0; Index < Set->Parts.Num(); ++Index)
		{
			const FName Name(*FString::Printf(TEXT("BuildPart_%d"), Index));
			TestNotNull(Name.ToString(), FindObjectFast<UStaticMeshComponent>(Structure, Name));
		}
	}
	World->DestroyWorld(false);
	return true;
}

#endif
