using UnrealBuildTool;

public class DeadSeason : ModuleRules
{
	public DeadSeason(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs; bUseUnity = false;          // each file on its own, so names in one never clash with another
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Json", "JsonUtilities",
			"NavigationSystem", "AIModule", "ImageCore", "StateTreeModule", "SmartObjectsModule", "PropertyBindingUtils", "UMG", "CommonUI", "CommonInput", "GameplayTags", "Slate", "SlateCore", "ProceduralMeshComponent", "RHI", "RenderCore", "AssetRegistry", "HTTP", "Sockets", "Networking" });
	}
}
