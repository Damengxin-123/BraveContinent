using UnrealBuildTool;
/** 连续道路控制点编辑器模块。 */
public class CoastalRoadEditor : ModuleRules
{
    /** 配置红色手柄和编辑器生命周期依赖。 */
    public CoastalRoadEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "CoastalRoad", "UnrealEd", "ComponentVisualizers", "InputCore", "RenderCore", "Slate", "SlateCore", "PropertyEditor" });
    }
}
