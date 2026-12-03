using UnrealBuildTool;
/// <summary>天柱山的区域加载与游历逻辑。</summary>
public class ValleyTour : ModuleRules
{
    /// <summary>使用世界分区原生接口。</summary>
    public ValleyTour(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","InputCore"});
    }
}
