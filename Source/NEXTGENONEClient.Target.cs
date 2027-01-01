using UnrealBuildTool;

public class NEXTGENONEClientTarget : TargetRules
{
    public NEXTGENONEClientTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Client;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("NEXTGENONE");
        DisablePlugins.AddRange(new[] { "ModelContextProtocol", "Terminal", "EditorToolset", "ModelingToolsEditorMode" });
    }
}
