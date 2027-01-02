// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class NEXTGENONE : ModuleRules
{
	public NEXTGENONE(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "AIModule", "GCFSM", "UMG", "InputCore", "EnhancedInput", "GameplayAbilities", "GameplayTags", "GameplayTasks", "NetCore", "ALSV4_CPP", "GameplayFoundation", "UIModule", "GameSettings", "OnlineServices" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "PhysicsCore", "GeometryCore", "Chaos", "ChaosCore", "DynamicItemCapture", "Niagara", "PCG", "ProceduralMeshComponent", "NavigationSystem", "GeometryCollectionEngine", "FieldSystemEngine", "CommonLoadingScreen", "LevelSequence", "MovieScene", "CinematicCamera" });

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry", "AssetTools", "BlueprintGraph", "MeshDescription", "StaticMeshDescription", "UMGEditor", "UnrealEd" });
		}
	}
}
