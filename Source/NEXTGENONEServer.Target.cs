using UnrealBuildTool;

public class NEXTGENONEServerTarget : TargetRules
{
    public NEXTGENONEServerTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Server;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("NEXTGENONE");
        DisablePlugins.AddRange(new[] { "ModelContextProtocol", "Terminal", "EditorToolset", "ModelingToolsEditorMode" });
    }
}
