using UnrealBuildTool;

public class DeadSeasonEditorTarget : TargetRules
{
	public DeadSeasonEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new string[] { "DeadSeason", "DeadSeasonEditor" });
	}
}
