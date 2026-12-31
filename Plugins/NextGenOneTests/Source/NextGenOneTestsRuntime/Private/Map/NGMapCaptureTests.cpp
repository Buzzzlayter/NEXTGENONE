#include "Map/UIMapCapture.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "Misc/AutomationTest.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UObjectHash.h"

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
