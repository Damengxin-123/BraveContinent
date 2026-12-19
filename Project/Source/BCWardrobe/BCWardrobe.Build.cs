using UnrealBuildTool;

/// <summary>可穿戴外观与角色身体分区，使用既有的角色装备与存档模块。</summary>
public class BCWardrobe : ModuleRules
{
    /// <summary>声明角色换装所需的运行时依赖。</summary>
    public BCWardrobe(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "GameplayTags", "LxARPG" });
    }
}
