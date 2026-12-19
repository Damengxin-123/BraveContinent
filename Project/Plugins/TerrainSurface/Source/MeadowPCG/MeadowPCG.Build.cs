using UnrealBuildTool;
/// <summary>提供保存到关卡的 PCG 景观区域和草坡布局节点。</summary>
public class MeadowPCG : ModuleRules
{
    /// <summary>声明原生 PCG、地形与遮挡数据的依赖。</summary>
    public MeadowPCG(ReadOnlyTargetRules Target) : base(Target)
    {
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","PCG"});
        PrivateDependencyModuleNames.AddRange(new[]{"Landscape","Projects"});
        if(Target.bBuildEditor) PrivateDependencyModuleNames.Add("UnrealEd");
    }
}
