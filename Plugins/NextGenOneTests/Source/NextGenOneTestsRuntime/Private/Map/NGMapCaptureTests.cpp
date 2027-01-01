#include "Map/UIMapCapture.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "Misc/AutomationTest.h"
#include "Map/UIMapZoom.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UObjectHash.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGMapZoomTest, "NextGenOne.Map.Zoom.PlayerAnchor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FNGMapZoomTest::RunTest(const FString& Parameters)
{
	for (const FVector2D Size : {FVector2D(1920, 1080), FVector2D(900, 1200)})
	{
		const double Pixels = Size.GetMax();
		const FVector2D Player(35000000., -29000000.);
		const FVector2D Asteroid = Player + FVector2D(500., -300.);
		FVector2D Focus = Player;
		FVector2D CaptureCenter = Focus;
		double Width = 70000000.;
		double CaptureWidth = Width * 1.25;
		int32 Captures = 0;
		for (int32 Frame = 0; Frame < 300; ++Frame)
		{
			if (Frame >= 120 && Frame < 150) Focus += FVector2D(4., 2.) * Width / Pixels;
			const double Target = Frame < 180 ? 2500. : 70000000.;
			const double Previous = Width;
			Width = UIMapZoom::AdvanceWidth(Width, Target, 16., 1. / 60.);
			TestTrue(TEXT("Wheel burst has bounded speed"), FMath::Abs(FMath::Loge(Width / Previous)) <= .1001);
			const auto UV = [&](FVector2D Point) { return FVector2D(.5) + (Point - CaptureCenter) / CaptureWidth; };
			if (!UIMapZoom::CanReuse(UV(Focus), Width, CaptureWidth))
			{
				CaptureCenter = Focus;
				CaptureWidth = Width * 1.25;
				++Captures;
			}
			const FBox2d Region = UIMapZoom::VisibleRegion(UV(Focus), Width, CaptureWidth, Size);
			TestTrue(TEXT("Crop stays inside capture"), Region.Min.GetMin() >= 0. && Region.Max.GetMax() <= 1.);
			for (FVector2D Point : {Player, Asteroid, Focus})
			{
				const FVector2D Actual = (UV(Point) - Region.Min) / Region.GetSize() * Size;
				const FVector2D Expected = Size * .5 + (Point - Focus) * Pixels / Width;
				TestTrue(TEXT("Pan and zoom preserve center and body locations across captures"), Actual.Equals(Expected, .001));
			}
		}
		TestTrue(TEXT("Reuse snapshots while scrolling"), Captures > 0 && Captures < 120);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGMapCaptureLifetimeTest, "NextGenOne.Map.Capture.WorldTeardown",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext |
	EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::EngineFilter)

bool FNGMapCaptureLifetimeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Created map world"), World)) return false;

	TWeakObjectPtr<UWorld> OldWorld = World;
	AUIMapCapture* Capture = World->SpawnActor<AUIMapCapture>();
	ADefaultPawn* Pawn = World->SpawnActor<ADefaultPawn>();
	TArray<TWeakObjectPtr<UTextureRenderTarget2D>> Targets;
	if (TestNotNull(TEXT("Spawned capture"), Capture) && TestNotNull(TEXT("Spawned pawn"), Pawn))
	{
		Capture->bFollowLocalPlayer = true;
		Capture->UpdateForPawn(Pawn, FVector::ZeroVector, true);
		TestNotNull(TEXT("Displayed frame exists"), Capture->GetOrCaptureMap());
		const FVector North = Capture->GetCameraUpVector();
		const FVector Player = Pawn->GetActorLocation();
		const FVector Asteroid = Player + North * 1200.;
		const float Width = Capture->MapBoundsWidth;
		const FVector2D Size(1920., 1080.);
		const auto CheckView = [&](double Pan)
		{
			const FVector2D Center = Capture->WorldToMapUV(Player + North * Pan);
			const FBox2d Region = UIMapZoom::VisibleRegion(Center, Width, Capture->GetCaptureWidth(), Size);
			const auto Pixel = [&](const FVector& Point)
			{
				return (Capture->WorldToMapUV(Point) - Region.Min) / Region.GetSize() * Size;
			};
			TestTrue(TEXT("Displayed camera keeps player aligned"), Pixel(Player).Equals(
				Size * .5 + FVector2D(0., Pan * Size.X / Width), .001));
			TestTrue(TEXT("Asteroid stays aligned with player"), (Pixel(Asteroid) - Pixel(Player)).Equals(
				FVector2D(0., -1200. * Size.X / Width), .001));
		};
		CheckView(0.);
		TestFalse(TEXT("Small drag reuses texture"), Capture->UpdateForPawn(Pawn, North * (Width * .04)));
		CheckView(Width * .04);
		TestTrue(TEXT("Long drag refreshes texture"), Capture->UpdateForPawn(Pawn, North * (Width * .2)));
		CheckView(Width * .2);

		TArray<UObject*> Objects;
		GetObjectsWithOuter(Capture, Objects);
		for (UObject* Object : Objects)
		{
			if (auto* Target = Cast<UTextureRenderTarget2D>(Object)) Targets.Add(Target);
		}
		TestEqual(TEXT("Both map buffers exist before teardown"), Targets.Num(), 2);
	}

	World->DestroyWorld(false);
	CollectGarbage(RF_NoFlags, true);
	for (const auto& Target : Targets)
	{
		TestFalse(TEXT("Map texture released"), Target.IsValid(true));
	}
	TestFalse(TEXT("Map capture did not retain the old world"), OldWorld.IsValid(true));
	return !HasAnyErrors();
}

#endif
