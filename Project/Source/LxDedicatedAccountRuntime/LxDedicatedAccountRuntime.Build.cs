using UnrealBuildTool;

/// <summary>仅编辑器联调和专用服务器加载的账号实现。</summary>
public class LxDedicatedAccountRuntime : ModuleRules
{
    /// <summary>沿用引擎 HTTP、SQLite 和密码派生库。</summary>
    public LxDedicatedAccountRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "LxARPG", "HTTPServer", "SQLiteCore", "Sockets" });
        AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL");
    }
}
