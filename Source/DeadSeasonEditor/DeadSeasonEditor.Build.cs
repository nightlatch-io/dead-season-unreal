using UnrealBuildTool;

/** Tools that only run in the editor: writes the State Trees people think with. */
public class DeadSeasonEditor : ModuleRules
{
	public DeadSeasonEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UnrealEd", "DeadSeason", "StateTreeModule", "StateTreeEditorModule", "PropertyBindingUtils", "GameplayTags" });
	}
}
