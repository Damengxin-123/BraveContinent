using UnrealBuildTool;

/// <summary>地形材质编辑器模块。</summary>
public class TerrainSurfaceEditor : ModuleRules
{
    /// <summary>声明模块编译依赖。</summary>
    public TerrainSurfaceEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "TerrainSurface", "Landscape", "UnrealEd", "MaterialEditor", "AssetDefinition", "AssetRegistry", "PropertyEditor", "Slate", "SlateCore" });
    }
}
