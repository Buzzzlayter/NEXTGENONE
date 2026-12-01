using UnrealBuildTool;

public class OnlineServices : ModuleRules
{
    public OnlineServices(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] { "EngineSettings", "OnlineBase", "OnlineSubsystem" });
        if (Target.Platform == UnrealTargetPlatform.Win64 && Target.Architecture == UnrealArch.X64)
        {
            PrivateDependencyModuleNames.Add("Steamworks");
            PrivateDefinitions.Add("NG_WITH_STEAM_LOBBY_MEMBERS=1");
        }
    }
}
