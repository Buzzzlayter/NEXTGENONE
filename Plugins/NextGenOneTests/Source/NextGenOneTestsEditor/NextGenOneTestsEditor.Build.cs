using UnrealBuildTool;

public class NextGenOneTestsEditor : ModuleRules
{
	public NextGenOneTestsEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"UnrealEd",
				"CQTest",
				"FunctionalTesting",
				"GameplayAbilities",
				"GameplayTags",
				"GameplayTasks",
				"GameplayFoundation",
				"EnhancedInput",
				"UIModule",
				"NEXTGENONE",
				"PCG",
				"Json"
			});
	}
}
