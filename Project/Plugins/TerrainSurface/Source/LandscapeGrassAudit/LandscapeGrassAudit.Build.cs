using UnrealBuildTool;
/// <summary>提供大陆地形草图烘焙和游戏预览检查。</summary>
public class LandscapeGrassAudit : ModuleRules
{
    /// <summary>声明编辑器、地形和实例组件依赖。</summary>
    public LandscapeGrassAudit(ReadOnlyTargetRules Target) : base(Target)
    {
        PrivateDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","Landscape","UnrealEd"});
    }
}
