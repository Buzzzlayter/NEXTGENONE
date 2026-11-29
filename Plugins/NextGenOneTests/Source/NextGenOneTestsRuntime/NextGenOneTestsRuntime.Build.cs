using UnrealBuildTool;

public class NextGenOneTestsRuntime : ModuleRules
{
	public NextGenOneTestsRuntime(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"CQTest",
				"GameplayAbilities",
				"GameplayTags",
				"GameplayTasks",
				"GameplayFoundation",
				"NEXTGENONE",
				"GCFSM",
				"UIModule",
				"UMG"
			});
	}
}
