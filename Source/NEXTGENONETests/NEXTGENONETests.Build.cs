using UnrealBuildTool;

public class NEXTGENONETests : ModuleRules
{
	public NEXTGENONETests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"GCFSM",
				"UIModule",
				"UMG"
			});
	}
}
