using UnrealBuildTool;

/// <summary>独立的地图建造工具，不参与游戏运行时。</summary>
public class WorldMapBake : ModuleRules
{
    /// <summary>引入分区、几何和编辑器原生接口。</summary>
    public WorldMapBake(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        // 5.9 网格分区公开头引用了引擎内部的材质缓存声明。
        PrivateIncludePaths.Add(System.IO.Path.Combine(EngineDirectory,"Source/Runtime/Engine/Internal"));
        PrivateDependencyModuleNames.AddRange(new[] { "RenderCore", "RHI", "DynamicMesh", "PhysicsCore", "MeshConversion", "Water" });
        PrivateDependencyModuleNames.AddRange(new[] { "StaticMeshDescription", "Json", "DataLayerEditor", "ValleyTour" });
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "MeshPartition", "MeshPartitionEditor", "GeometryCore", "MeshDescription", "AssetRegistry", "UnrealEd" });
    }
}
