#pragma once

#include "CoreMinimal.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Tasks/Task.h"

/**
 * UE 5.9 的三项启动自检会把本地化格式化结果与英文原文逐字比较。
 * 只在对应测试内借用引擎英文模板，保留实际格式化过程、断言、错误上报和当前地区设置。
 */
class FLxSmokeTestLocalization final
{
public:
	/** 随编辑器模块注册，在启动自检和手动复测时使用相同规则。 */
	FLxSmokeTestLocalization()
	{
		// 启动自检早于编辑器初始化完成，利用其余模块加载的时间预取原文。
		if (!IsRunningCommandlet()) PrepareTemplates();
		auto& Framework = FAutomationTestFramework::Get();
		Framework.OnTestStartEvent.AddRaw(this, &FLxSmokeTestLocalization::Begin);
		Framework.OnTestEndEvent.AddRaw(this, &FLxSmokeTestLocalization::End);
	}

	/** 模块卸载时解除监听，处理热重载中断用例的情况。 */
	~FLxSmokeTestLocalization()
	{
		auto& Framework = FAutomationTestFramework::Get();
		Framework.OnTestStartEvent.RemoveAll(this);
		Framework.OnTestEndEvent.RemoveAll(this);
		Restore();
		TemplateTask.Wait();
	}

private:
	/** 只为中文编辑器读取一次引擎原文，其他语言不加载附加资源。 */
	bool PrepareTemplates()
	{
		if (!FTextLocalizationManager::Get().GetLocalizedLanguageName().StartsWith(TEXT("zh"))) return false;
		if (TemplateTask.IsValid()) return true;
		TemplateTask = UE::Tasks::Launch(UE_SOURCE_LOCATION, []
		{
			FTextLocalizationResource All, Selected;
			const FString Path = FPaths::EngineContentDir() / TEXT("Localization/Engine/en/Engine.locres");
			if (!All.LoadFromFile(Path, 0)) return Selected;
			const FTextKey Errors(TEXT("UE::UnifiedErrorTest"));
			const FTextKey Formats(TEXT("StructuredLogFormatTest"));
			for (const auto& Pair : All.Entries)
			{
				if (Pair.Key.GetNamespace() == Errors || Pair.Key.GetNamespace() == Formats)
					Selected.Entries.Add(Pair.Key, Pair.Value);
			}
			return Selected;
		}, UE::Tasks::ETaskPriority::BackgroundNormal);
		return true;
	}

	/** 只替换当前引擎中原文哈希一致的测试条目。缺少资源时继续运行原测试。 */
	void UseTemplates(const FTextKey& Namespace, std::initializer_list<const TCHAR*> Keys)
	{
		if (!PrepareTemplates()) return;
		auto& Manager = FTextLocalizationManager::Get();
		const auto& Templates = TemplateTask.GetResult();
		FTextLocalizationResource Overrides;
		for (const TCHAR* Key : Keys)
		{
			const FTextId Id(Namespace, FTextKey(Key));
			const auto* Source = Templates.Entries.Find(Id);
			if (!Source || !Source->LocalizedString) continue;

			const FString& Native = *Source->LocalizedString;
			const auto Localized = Manager.FindDisplayString(Namespace, Id.GetKey(), &Native);
			FString ResourcePath;
			if (!Localized || *Localized == Native || !Manager.GetLocResID(Namespace, Id.GetKey(), ResourcePath)) continue;

			const FTextKey ResourceId(ResourcePath);
			Previous.AddEntry(Namespace, Id.GetKey(), Source->SourceStringHash, Localized.ToSharedRef(), 0,
				ResourceId, TextLocalizationResourceUtil::GetLocalizationTargetPathIdFromLocResId(ResourceId));
			Overrides.Entries.Add(Id, *Source);
		}
		if (!Overrides.IsEmpty()) Manager.UpdateFromLocalizationResource(Overrides);
	}

	/** 仅匹配引擎已知用例，保持项目测试和其他引擎自检的语言环境。 */
	void Begin(FAutomationTestBase* Test)
	{
		const FString Name = Test->GetTestName();
		if (Name == TEXT("FUnifiedErrorTest_CreateErrorMessage"))
			UseTemplates(TEXT("UE::UnifiedErrorTest"), {TEXT("Empty"), TEXT("WithInt"), TEXT("WithUint"),
				TEXT("WithIntString"), TEXT("WithIntStringFloat"), TEXT("WithArray"), TEXT("WithStruct")});
		else if (Name == TEXT("FUnifiedErrorTest_CreateErrorMessageWithContext"))
			UseTemplates(TEXT("UE::UnifiedErrorTest"), {TEXT("Empty"), TEXT("WithInt"), TEXT("StringContext")});
		else if (Name == TEXT("FStructuredLogFormatTest"))
			UseTemplates(TEXT("StructuredLogFormatTest"), {TEXT("EmitterSubheaderText"), TEXT("ObjectX")});
	}

	/** 测试失败时也恢复原译文。 */
	void End(FAutomationTestBase*) { Restore(); }

	/** 还原进入测试时的本地化内容及来源，避免影响后续用例。 */
	void Restore()
	{
		if (Previous.IsEmpty()) return;
		FTextLocalizationManager::Get().UpdateFromLocalizationResource(Previous);
		Previous.Entries.Reset();
	}

	/** 后台只读取资源，编辑器中的文本更新和恢复都在测试线程上完成。 */
	UE::Tasks::TTask<FTextLocalizationResource> TemplateTask;

	/** 仅在当前同步测试执行期间保存变更前的条目。 */
	FTextLocalizationResource Previous;
};
