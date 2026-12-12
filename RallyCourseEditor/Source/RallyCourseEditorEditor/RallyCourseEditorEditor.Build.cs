using UnrealBuildTool;

public class RallyCourseEditorEditor : ModuleRules
{
    public RallyCourseEditorEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "Slate", "SlateCore", "UnrealEd",
            "LevelEditor", "PropertyEditor", "RallyCourseEditorRuntime"
        });
        PrivateDependencyModuleNames.AddRange(new[] { "Projects", "ToolMenus", "InputCore" });
    }
}
