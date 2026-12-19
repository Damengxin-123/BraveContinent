using UnrealBuildTool;
/// <summary>独立景观预设及共用的实例距离管理。</summary>
public class MeadowScenes : ModuleRules
{
    /// <summary>声明 PCG 区域、运行时网格和编辑器面板依赖。</summary>
    public MeadowScenes(ReadOnlyTargetRules Target) : base(Target)
    {
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","PCG","MeadowPCG"});
        PrivateDependencyModuleNames.AddRange(new[]{"Landscape","Projects"});
        if(Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new[]{"UnrealEd","PropertyEditor","Slate","SlateCore"});
    }
}
