using UnrealBuildTool;

/// <summary>地形材质运行时模块。</summary>
public class TerrainSurface : ModuleRules
{
    /// <summary>声明模块编译依赖。</summary>
    public TerrainSurface(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Landscape" });
    }
}
