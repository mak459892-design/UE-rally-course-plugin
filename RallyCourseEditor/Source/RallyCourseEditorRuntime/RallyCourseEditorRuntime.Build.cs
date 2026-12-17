using UnrealBuildTool;

public class RallyCourseEditorRuntime : ModuleRules
{
    public RallyCourseEditorRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "PhysicsCore", "ProceduralMeshComponent", "PCG", "Landscape"
        });
        // FHeightmapAccessor's Landscape write path references foliage integration symbols.
        PrivateDependencyModuleNames.Add("Foliage");
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("UnrealEd");
            PrivateDependencyModuleNames.Add("AssetRegistry");
            PrivateDependencyModuleNames.Add("AssetTools");
            PrivateDependencyModuleNames.Add("DesktopPlatform");
            PrivateDependencyModuleNames.Add("LandscapePatch");
        }
    }
}
