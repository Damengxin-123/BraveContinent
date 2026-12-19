using UnrealBuildTool;
using System.IO;

/// <summary>依据大陆场景遮挡烘焙数据排除地形草。</summary>
public class TerrainGrassCover : ModuleRules
{
    /// <summary>声明原生草排除和编辑器烘焙所需依赖。</summary>
    public TerrainGrassCover(ReadOnlyTargetRules Target) : base(Target)
    {
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Landscape", "Projects" });
        if (Target.bBuildEditor) PrivateDependencyModuleNames.Add("UnrealEd");
        RuntimeDependencies.Add("$(PluginDir)/Resources/GrassCover.bin", StagedFileType.UFS);
    }
}
