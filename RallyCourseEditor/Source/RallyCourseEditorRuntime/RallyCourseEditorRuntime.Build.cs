using UnrealBuildTool;

public class RallyCourseEditorRuntime : ModuleRules
{
    public RallyCourseEditorRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "ProceduralMeshComponent", "PCG"
        });
    }
}
