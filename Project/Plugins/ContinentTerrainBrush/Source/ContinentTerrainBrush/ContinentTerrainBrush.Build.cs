using UnrealBuildTool;

/** 注册跨区块雕刻所用的编辑器依赖。 */
public class ContinentTerrainBrush : ModuleRules
{
    /** 声明网格分区、视口交互及临时网格所需模块。 */
    public ContinentTerrainBrush(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateIncludePaths.Add(System.IO.Path.Combine(EngineDirectory, "Source/Runtime/Engine/Internal"));
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd",
            "LevelEditor", "Slate", "RenderCore", "EditorFramework", "SlateCore", "InputCore", "MeshConversion", "MeshDescription", "StaticMeshDescription", "GeometryCore", "GeometryFramework", "MeshPartition", "MeshPartitionEditor" });
    }
}
