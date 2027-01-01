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
	const FVector Right = FVector::RightVector;
	const FVector North = FVector::ForwardVector;
	const FVector Player(35000000., -29000000., 300.);
	const FVector2D Anchor(.41, -.23);
	double Width = 70000000.;
	FVector Focus = Player - FVector(-Anchor.Y, Anchor.X, 0.) * Width;
	for (const double Next : {60000000., 48000000., 63000000., 2600000., 22000., 2500., 70000000.})
	{
		Focus += UIMapZoom::PanStep(Anchor, Right, North, Width, Next);
		const FVector Offset = Player - Focus;
		const FVector2D Projected(Offset.Y / Next, -Offset.X / Next);
		TestTrue(TEXT("Player under cursor remains anchored during zoom and reversal"), Projected.Equals(Anchor, 1.e-8));
		TestTrue(TEXT("Center zoom preserves focus"), UIMapZoom::PanStep(FVector2D::ZeroVector, Right, North, Width, Next).IsZero());
		Width = Next;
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
		Capture->UpdateForPawn(Pawn, FVector(1000, 0, 0), true);

		TArray<UObject*> Objects;
		GetObjectsWithOuter(Capture, Objects);
		for (UObject* Object : Objects)
		{
			if (auto* Target = Cast<UTextureRenderTarget2D>(Object)) Targets.Add(Target);
		}
		TestEqual(TEXT("Displayed and pending frames exist before teardown"), Targets.Num(), 2);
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
