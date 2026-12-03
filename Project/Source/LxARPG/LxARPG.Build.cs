using System.IO;
using UnrealBuildTool;

/// <summary>LxARPG UI 及其运行代码依赖，保留原模块名以兼容后续资产接入。</summary>
public class LxARPG : ModuleRules
{
    /// <summary>声明迁移代码需要的引擎模块，不引用原项目目录或二进制文件。</summary>
    public LxARPG(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicIncludePaths.Add(ModuleDirectory);
        PublicIncludePaths.Add(Path.GetFullPath(Path.Combine(ModuleDirectory, "..")));
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "OnlineSubsystem", "OnlineSubsystemUtils",
            "Niagara", "AnimGraphRuntime", "InputCore", "EnhancedInput", "UMG", "HeadMountedDisplay", "Slate", "SlateCore",
            "Json", "JsonUtilities", "HTTP", "GameplayTags", "DeveloperSettings", "ModularGameplay", "AIModule", "NavigationSystem",
            "CoastalRoad", "ProceduralMeshComponent", "Water", "RHI", "RenderCore", "Landscape"
        });

        PrivateDependencyModuleNames.AddRange(new[] { "PhysicsCore", "IKRig", "Sockets" });
        if (Target.bBuildEditor) PrivateDependencyModuleNames.Add("AssetRegistry");
    }
}
