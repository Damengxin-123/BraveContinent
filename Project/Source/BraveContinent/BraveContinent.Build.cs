using UnrealBuildTool;

/// <summary>游戏主模块的依赖与编译配置。</summary>
public class BraveContinent : ModuleRules
{
	/// <summary>配置 C++ 游戏逻辑使用的基础引擎模块。</summary>
	public BraveContinent(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		// 仅编辑器预览需要读取关卡透视视口，打包后的草甸直接跟随玩家。
		if (Target.bBuildEditor)
			PrivateDependencyModuleNames.Add("UnrealEd");
		// 临时刷怪点用开发自动化专用的原生标签隔离存档。
		if (Target.WithAutomationTests)
			PrivateDependencyModuleNames.Add("GameplayTags");
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UMG", "DeveloperSettings", "AIModule" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "NavigationSystem", "MassCore", "MassEntity", "LxARPG", "Landscape", "Niagara" });
	}
}
