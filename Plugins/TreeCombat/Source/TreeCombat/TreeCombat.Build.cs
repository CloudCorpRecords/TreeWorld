using UnrealBuildTool;

public class TreeCombat : ModuleRules
{
	public TreeCombat(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Slate",
			"SlateCore",
			"Niagara",
			"MoviePlayer"
		});
	}
}
