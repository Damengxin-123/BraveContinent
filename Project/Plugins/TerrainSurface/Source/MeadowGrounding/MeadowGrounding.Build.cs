using UnrealBuildTool;
/// <summary>草坡景观贴地节点和编辑器移动预览。</summary>
public class MeadowGrounding : ModuleRules
{
    /// <summary>原生 PCG 点、地形碰撞和编辑器移动监听的依赖。</summary>
    public MeadowGrounding(ReadOnlyTargetRules Target) : base(Target)
    {
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","PCG"});
        PrivateDependencyModuleNames.AddRange(new[]{"Landscape","MeadowPCG"});
        if(Target.bBuildEditor) PrivateDependencyModuleNames.Add("UnrealEd");
    }
}
