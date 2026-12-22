using UnrealBuildTool;

public class DeadSeason : ModuleRules
{
	public DeadSeason(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Json", "JsonUtilities",
			"NavigationSystem", "AIModule", "UMG", "Slate", "SlateCore", "ProceduralMeshComponent", "RHI", "RenderCore", "AssetRegistry", "HTTP", "Sockets", "Networking" });
	}
}
