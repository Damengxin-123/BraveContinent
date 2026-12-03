using UnrealBuildTool;

/// <summary>独立组合及砖墙运行时模块，仅依赖引擎功能。</summary>
public class CoastalRoad : ModuleRules
{
    /// <summary>配置运行时和编辑器共同需要的网格描述功能。</summary>
    public CoastalRoad(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrecompileForTargets = PrecompileTargetsType.Any;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ProceduralMeshComponent", "Niagara" });
        PrivateDependencyModuleNames.AddRange(new[] { "Landscape", "Water", "GeometryCore", "GeometryAlgorithms", "NavigationSystem", "MeshDescription", "StaticMeshDescription", "RenderCore", "RHI" });
        if (Target.bBuildEditor) PrivateDependencyModuleNames.Add("AssetRegistry");
    }
}
