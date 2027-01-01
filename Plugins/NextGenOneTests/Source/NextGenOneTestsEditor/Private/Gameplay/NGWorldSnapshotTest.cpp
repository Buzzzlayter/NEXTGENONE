#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/Space/NGCelestialBody.h"
#include "Gameplay/Space/NGSolarSystemGenerator.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PCGComponent.h"
#include "PCGManagedResource.h"
#include "PlayInEditorDataTypes.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
constexpr TCHAR SolarMap[] = TEXT("/Game/Space/L_SolarSystemPrototype");

struct FSnapshot
{
	int32 Seed = 0;
	bool bOrbitsMoving = false;
	double SampleTime = 0.0;
	TArray<FString> Bodies;
	TArray<FString> BodyPositions;
	TArray<FString> CosmeticBodies;
	TArray<FString> Belt;
};

FString PositionKey(const FVector& Position)
{
	return FString::Printf(TEXT("%.0f, %.0f, %.0f"), Position.X, Position.Y, Position.Z);
}

FString CollisionKey(const UPrimitiveComponent& Component)
{
	return FString::Printf(TEXT("%s:%d"), *Component.GetCollisionProfileName().ToString(),
		static_cast<int32>(Component.GetCollisionEnabled()));
}

bool Observe(UWorld& World, FSnapshot& Out, FString& WaitingFor)
{
	ANGSolarSystemGenerator* Generator = nullptr;
	for (TActorIterator<ANGSolarSystemGenerator> It(&World); It; ++It)
	{
		if (Generator)
		{
			WaitingFor = TEXT("expected exactly one solar generator");
			return false;
		}
		Generator = *It;
	}
	if (!Generator || !Generator->HasActorBegunPlay())
	{
		WaitingFor = TEXT("solar generator BeginPlay");
		return false;
	}

	UPCGComponent* PCG = Generator->FindComponentByClass<UPCGComponent>();
	if (!PCG || PCG->GetOwner() != Generator || !PCG->GetGraph() || PCG->IsPartitioned()
		|| PCG->IsGenerating() || PCG->IsGenerationInProgress() || PCG->IsCleaningUp()
		|| !PCG->AreManagedResourcesAccessible())
	{
		WaitingFor = TEXT("non-partitioned solar belt PCG graph, finished generation and accessible resources");
		return false;
	}

	Out.Seed = PCG->Seed;
	Out.bOrbitsMoving = Generator->IsActorTickEnabled();
	Out.SampleTime = World.GetTimeSeconds();
	TSet<FName> Ids;
	for (TActorIterator<ANGCelestialBody> It(&World); It; ++It)
	{
		ANGCelestialBody* Body = *It;
		if (Body->GetOwner() != Generator) continue;
		const FName Id = Body->GetPlanetId();
		const double Radius = Body->GetSurfaceRadius();
		const FVector Position = Body->GetActorLocation();
		if (!Body->HasActorBegunPlay() || Id.IsNone() || Ids.Contains(Id)
			|| !FMath::IsFinite(Radius) || Position.ContainsNaN())
		{
			WaitingFor = TEXT("unique finite celestial bodies after BeginPlay");
			return false;
		}
		Ids.Add(Id);
		TArray<UPrimitiveComponent*> Primitives;
		Body->GetComponents(Primitives);
		TArray<FString> Collision;
		for (const UPrimitiveComponent* Primitive : Primitives)
		{
			if (Primitive && Primitive->IsRegistered() && Primitive->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
				Collision.Add(CollisionKey(*Primitive));
		}
		Collision.Sort();
		const FString Record = FString::Printf(TEXT("%s | seed=%d | radius_cm=%.2f | role=%d | collision=%s"),
			*Id.ToString(), Body->GetSeed(), Radius, static_cast<int32>(Body->GetLocalRole()), *FString::Join(Collision, TEXT(",")));
		if (Id == FName(TEXT("Sun")))
		{
			Out.CosmeticBodies.Add(Record + TEXT(" | position_cm=") + PositionKey(Position));
			continue;
		}
		if (Radius <= 0.0 || !Body->GetActorEnableCollision() || Collision.IsEmpty())
		{
			WaitingFor = FString::Printf(TEXT("positive radius and enabled collision for %s"), *Id.ToString());
			return false;
		}
		Out.Bodies.Add(Record);
		Out.BodyPositions.Add(Id.ToString() + TEXT(" | position_cm=") + PositionKey(Position));
	}

	bool bInvalidInstance = false;
	TSet<const UInstancedStaticMeshComponent*> Seen;
	PCG->ForEachManagedResource([&](UPCGManagedResource* Resource)
	{
		auto* Managed = Cast<UPCGManagedISMComponent>(Resource);
		if (!Managed) return;
		const UInstancedStaticMeshComponent* Instances = Managed->GetComponent();
		if (!Instances || !Instances->IsRegistered() || Instances->GetWorld() != &World || !Instances->GetStaticMesh())
		{
			bInvalidInstance = true;
			return;
		}
		if (Seen.Contains(Instances)) return;
		Seen.Add(Instances);
		for (int32 Index = 0; Index < Instances->GetInstanceCount(); ++Index)
		{
			FTransform Transform;
			if (!Instances->GetInstanceTransform(Index, Transform, true) || Transform.ContainsNaN())
			{
				bInvalidInstance = true;
				continue;
			}
			const FVector Scale = Transform.GetScale3D();
			const FQuat Rotation = Transform.GetRotation();
			Out.Belt.Add(FString::Printf(TEXT("%s | position_cm=%s | scale=%.4f,%.4f,%.4f | rotation=%s | collision=%s"),
				*Instances->GetStaticMesh()->GetPathName(), *PositionKey(Transform.GetLocation()), Scale.X, Scale.Y, Scale.Z,
				*Rotation.Rotator().ToString(), *CollisionKey(*Instances)));
		}
	});
	if (bInvalidInstance || Out.Bodies.IsEmpty() || Out.Belt.IsEmpty())
	{
		WaitingFor = TEXT("nonempty generated gameplay bodies and valid PCG-managed belt instances");
		return false;
	}
	Out.Bodies.Sort();
	Out.BodyPositions.Sort();
	Out.CosmeticBodies.Sort();
	Out.Belt.Sort();
	return true;
}

void SetRecords(FJsonObject& Object, const FString& Field, const TArray<FString>& Records)
{
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const FString& Record : Records) Values.Add(MakeShared<FJsonValueString>(Record));
	Object.SetArrayField(Field, MoveTemp(Values));
}

bool SaveJson(const FString& Path, const TSharedRef<FJsonObject>& Object)
{
	FString Serialized;
	const auto Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Serialized);
	return FJsonSerializer::Serialize(Object, Writer) && FFileHelper::SaveStringToFile(Serialized, *Path);
}

bool SaveSnapshot(const FString& Path, const FSnapshot& Snapshot)
{
	const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	Object->SetStringField(TEXT("map"), SolarMap);
	Object->SetStringField(TEXT("net_mode"), TEXT("standalone"));
	Object->SetNumberField(TEXT("seed"), Snapshot.Seed);
	Object->SetBoolField(TEXT("orbits_moving"), Snapshot.bOrbitsMoving);
	Object->SetNumberField(TEXT("sample_game_seconds"), Snapshot.SampleTime);
	SetRecords(*Object, TEXT("gameplay_bodies"), Snapshot.Bodies);
	SetRecords(*Object, TEXT("body_positions"), Snapshot.BodyPositions);
	SetRecords(*Object, TEXT("cosmetic_observations"), Snapshot.CosmeticBodies);
	SetRecords(*Object, TEXT("pcg_belt"), Snapshot.Belt);
	return SaveJson(Path, Object);
}

void CompareRecords(const FString& Category, const TArray<FString>& First, const TArray<FString>& Second, TArray<FString>& Differences)
{
	int32 A = 0;
	int32 B = 0;
	while (A < First.Num() || B < Second.Num())
	{
		if (A < First.Num() && B < Second.Num() && First[A] == Second[B])
		{
			++A;
			++B;
		}
		else if (B == Second.Num() || (A < First.Num() && First[A] < Second[B]))
		{
			Differences.Add(Category + TEXT(" removed: ") + First[A++]);
		}
		else
		{
			Differences.Add(Category + TEXT(" added: ") + Second[B++]);
		}
	}
}

class FNGWorldSnapshotCommand final : public IAutomationLatentCommand
{
public:
	explicit FNGWorldSnapshotCommand(FAutomationTestBase& InTest)
		: Test(InTest), Folder(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/NEXTGENONE/WorldSnapshot"),
			FGuid::NewGuid().ToString(EGuidFormats::Digits))) {}
	~FNGWorldSnapshotCommand() override { EndOwnedSession(); }

	bool Update() override
	{
		const double Now = FPlatformTime::Seconds();
		if (Phase == EPhase::Start)
		{
			if (!GEditor || GEditor->IsPlayingSessionInEditor() || GEditor->IsPlaySessionRequestQueued())
			{
				Test.AddError(TEXT("World snapshot requires an idle editor."));
				return true;
			}
			if (!IFileManager::Get().MakeDirectory(*Folder, true) && !IFileManager::Get().DirectoryExists(*Folder))
			{
				Test.AddError(TEXT("Cannot create WorldSnapshot artifact directory."));
				return true;
			}
			PlaySettings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage()));
			PlaySettings->SetRunUnderOneProcess(true);
			PlaySettings->SetPlayNetMode(EPlayNetMode::PIE_Standalone);
			PlaySettings->SetPlayNumberOfClients(1);
			PlaySettings->bLaunchSeparateServer = false;
			FRequestPlaySessionParams Params;
			Params.WorldType = EPlaySessionWorldType::PlayInEditor;
			Params.SessionDestination = EPlaySessionDestinationType::InProcess;
			Params.EditorPlaySettings = PlaySettings.Get();
			Params.GlobalMapOverride = SolarMap;
			Params.bAllowOnlineSubsystem = false;
			GEditor->RequestPlaySession(Params);
			bOwnSession = true;
			Phase = EPhase::Observe;
			Deadline = Now + 90.0;
			return false;
		}
		if (Phase == EPhase::Cleanup)
		{
			if (GEditor && (GEditor->IsPlayingSessionInEditor() || GEditor->IsPlaySessionRequestQueued()))
			{
				if (Now < Deadline) return false;
				Test.AddError(TEXT("Owned PIE session did not finish before cleanup deadline."));
				return true;
			}
			bOwnSession = false;
			if (bFailed) return true;
			if (RunIndex == 1) return Compare();
			++RunIndex;
			Phase = EPhase::Start;
			return false;
		}
		UWorld* PlayWorld = nullptr;
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType != EWorldType::PIE || !Context.World()) continue;
				if (PlayWorld) return Fail(TEXT("Expected only one owned PIE world."));
				PlayWorld = Context.World();
			}
		}
		FString WaitingFor = TEXT("standalone PIE on solar map");
		FSnapshot Snapshot;
		if (PlayWorld && PlayWorld->HasBegunPlay() && PlayWorld->GetNetMode() == NM_Standalone
			&& UWorld::RemovePIEPrefix(PlayWorld->GetOutermost()->GetName(), nullptr) == SolarMap
			&& Observe(*PlayWorld, Snapshot, WaitingFor))
		{
			const FString Path = FPaths::Combine(Folder, FString::Printf(TEXT("run%d.json"), RunIndex + 1));
			if (!SaveSnapshot(Path, Snapshot)) return Fail(TEXT("Cannot write snapshot JSON."));
			Snapshots[RunIndex] = MoveTemp(Snapshot);
			Test.AddInfo(FString::Printf(TEXT("Snapshot %d: seed=%d, bodies=%d, belt=%d, file=%s"), RunIndex + 1,
				Snapshots[RunIndex].Seed, Snapshots[RunIndex].Bodies.Num(), Snapshots[RunIndex].Belt.Num(), *Path));
			return Finish();
		}
		if (Now >= Deadline) return Fail(FString::Printf(TEXT("Snapshot readiness timeout: %s"), *WaitingFor));
		return false;
	}

private:
	enum class EPhase { Start, Observe, Cleanup };

	bool Compare()
	{
		const FSnapshot& First = Snapshots[0];
		const FSnapshot& Second = Snapshots[1];
		TArray<FString> Differences;
		if (First.Seed != Second.Seed) Differences.Add(TEXT("PCG seed changed between runs"));
		if (First.bOrbitsMoving != Second.bOrbitsMoving) Differences.Add(TEXT("Orbit mode changed between runs"));
		CompareRecords(TEXT("body"), First.Bodies, Second.Bodies, Differences);
		CompareRecords(TEXT("PCG belt"), First.Belt, Second.Belt, Differences);
		const bool bComparePositions = !First.bOrbitsMoving && !Second.bOrbitsMoving;
		if (bComparePositions) CompareRecords(TEXT("body position"), First.BodyPositions, Second.BodyPositions, Differences);
		const TSharedRef<FJsonObject> Diff = MakeShared<FJsonObject>();
		Diff->SetBoolField(TEXT("match"), Differences.IsEmpty());
		Diff->SetBoolField(TEXT("compared_body_positions"), bComparePositions);
		Diff->SetNumberField(TEXT("difference_count"), Differences.Num());
		SetRecords(*Diff, TEXT("differences"), Differences);
		const FString Path = FPaths::Combine(Folder, TEXT("diff.json"));
		if (!SaveJson(Path, Diff)) Test.AddError(TEXT("Cannot write snapshot diff."));
		else if (!Differences.IsEmpty())
			Test.AddError(FString::Printf(TEXT("%d snapshot differences, first: %s; full diff: %s"), Differences.Num(), *Differences[0], *Path));
		else Test.AddInfo(FString::Printf(TEXT("Snapshot records match; compared body positions=%d; diff=%s"), bComparePositions, *Path));
		return true;
	}
	bool Fail(const FString& Reason)
	{
		Test.AddError(Reason);
		bFailed = true;
		return Finish();
	}
	bool Finish()
	{
		EndOwnedSession();
		Phase = EPhase::Cleanup;
		Deadline = FPlatformTime::Seconds() + 15.0;
		return false;
	}
	void EndOwnedSession()
	{
		if (!bOwnSession || !GEditor) return;
		if (GEditor->IsPlaySessionRequestQueued()) GEditor->CancelRequestPlaySession();
		if (GEditor->IsPlayingSessionInEditor()) GEditor->RequestEndPlayMap();
	}

	FAutomationTestBase& Test;
	FString Folder;
	TStrongObjectPtr<ULevelEditorPlaySettings> PlaySettings;
	FSnapshot Snapshots[2];
	EPhase Phase = EPhase::Start;
	int32 RunIndex = 0;
	double Deadline = 0.0;
	bool bOwnSession = false;
	bool bFailed = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNGWorldSnapshotTest, "NGPlaytest.World.SameSeedSnapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNGWorldSnapshotTest::RunTest(const FString& Parameters)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("unattended")))
	{
		AddError(TEXT("Run this scenario in the isolated unattended Run-NGAutomation.ps1 process."));
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FNGWorldSnapshotCommand>(*this));
	return true;
}

#endif
