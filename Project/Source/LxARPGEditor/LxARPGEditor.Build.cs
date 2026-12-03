using UnrealBuildTool;

/// <summary>玩法配置编辑器，不依赖任何程序化场景生成模块。</summary>
public class LxARPGEditor : ModuleRules
{
    /// <summary>声明图编辑、蓝图布局与样例资产构建依赖。</summary>
    public LxARPGEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "LxARPG" });
        PrivateDependencyModuleNames.Add("LevelSequence"); // 仅清理动画的失效编辑回链。
        PrivateDependencyModuleNames.AddRange(new[] { "AIModule", "ApplicationCore", "AssetTools", "AssetRegistry", "BlueprintGraph", "Kismet", "KismetCompiler", "EditorFramework", "GraphEditor", "GameplayTags", "GameplayTagsEditor", "InputCore", "Json", "JsonUtilities", "PropertyEditor", "Slate", "SlateCore", "ToolMenus", "UMG", "UMGEditor", "UnrealEd" });
    }
}
