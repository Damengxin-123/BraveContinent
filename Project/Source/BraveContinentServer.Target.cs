using UnrealBuildTool;

/// <summary>勇者大陆无窗口游戏专用服务器的构建目标。</summary>
public class BraveContinentServerTarget : TargetRules
{
	/// <summary>使用与游戏端相同的运行时模块和编译规则。</summary>
	public BraveContinentServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new[] { "BraveContinent", "LxARPG", "BCWardrobe", "LxDedicatedAccountRuntime" });
	}
}
