using UnrealBuildTool;

/// <summary>Niagara 中文名称编辑器模块的构建配置。</summary>
public class NiagaraChinese : ModuleRules
{
    /// <summary>配置本地化所需的核心模块。</summary>
    public NiagaraChinese(ReadOnlyTargetRules Target) : base(Target)
    {
        PrivateDependencyModuleNames.Add("Core");
    }
}
