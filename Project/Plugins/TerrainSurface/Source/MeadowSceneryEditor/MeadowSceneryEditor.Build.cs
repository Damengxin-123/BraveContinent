using UnrealBuildTool;
/// <summary>草甸景观的编辑器生成工具。</summary>
public class MeadowSceneryEditor : ModuleRules
{
    /// <summary>声明生成布局、编辑器面板和脚本桥接依赖。</summary>
    public MeadowSceneryEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine"});
        PrivateDependencyModuleNames.AddRange(new[]{"InputCore","Slate","SlateCore","ToolMenus","UnrealEd","LevelEditor","PythonScriptPlugin"});
    }
}
