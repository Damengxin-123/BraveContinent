#include "Modules/ModuleManager.h"
#include "AssetToolsModule.h"
#include "DetailCategoryBuilder.h"
#include "LxARPG/LxSource/Systems/GameMode/LxLevelSettings.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailCustomization.h"
#include "LxARPG/LxSource/World/AINavigation/LxAIRouteActor.h"
#include "LxAIBehaviorTreeAssetTypeActions.h"
#include "LxInstantCombatAssetEditor.h"
#include "LxInteractionTreeAssetTypeActions.h"
#include "LxSkillFlowAssetTypeActions.h"
#include "LxProfessionTreeAssetTypeActions.h"
#include "LxQuestSeriesAssetTypeActions.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Runtime/Launch/Resources/Version.h"

#if WITH_DEV_AUTOMATION_TESTS && ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION == 9
#include "Tests/LxSmokeTestLocalization.h"
#endif

namespace
{
    /** 仅展示项目配置，过滤引擎和插件附加的分类。 */
    class FLxLevelSettingsDetails final : public IDetailCustomization
    {
    public:
        /** 按当前编辑器实际生成的分类隐藏继承项。 */
        virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
        {
            TArray<FName> Categories;
            Builder.GetCategoryNames(Categories);
            for (FName Category : Categories)
                if (Category != TEXT("启动设置")) Builder.HideCategory(Category);
        }
    };

    /** 将直接编辑的数量输入放在路线详情中，数量始终来自样条。 */
    class FLxAIRouteDetails final : public IDetailCustomization
    {
    public:
        /** 供属性编辑器为当前选择创建详情布局。 */
        static TSharedRef<IDetailCustomization> MakeInstance()
        {
            return MakeShared<FLxAIRouteDetails>();
        }

        /** 显示实际路径点数量，并让一次提交对应一次撤销。 */
        virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
        {
            TArray<TWeakObjectPtr<UObject>> Objects;
            DetailBuilder.GetObjectsBeingCustomized(Objects);
            TArray<TWeakObjectPtr<ALxAIRouteActor>> Routes;
            for (const auto& Object : Objects)
                if (auto* Route = Cast<ALxAIRouteActor>(Object.Get())) Routes.Add(Route);
            if (Routes.IsEmpty()) return;

            const FText Label = NSLOCTEXT("LxAIRouteDetails", "PointCount", "路径点数量");
            const FText Help = NSLOCTEXT("LxAIRouteDetails", "PointCountHelp", "输入数量后按回车应用。增加时延续末段方向，减少时从末端移除。");
            DetailBuilder.EditCategory(TEXT("AI导航")).AddCustomRow(Label)
                .NameContent()[SNew(STextBlock).Text(Label).ToolTipText(Help).Font(IDetailLayoutBuilder::GetDetailFont())]
                .ValueContent().MinDesiredWidth(90.0f)
                [
                    SNew(SNumericEntryBox<int32>).MinValue(0).AllowSpin(false)
                    .Font(IDetailLayoutBuilder::GetDetailFont()).ToolTipText(Help)
                    // 始终读实际点数，按钮和原生样条工具修改后自动同步。
                    .Value_Lambda([Routes]() -> TOptional<int32>
                    {
                        TOptional<int32> Count;
                        for (const auto& WeakRoute : Routes)
                        {
                            if (const auto* Route = WeakRoute.Get())
                            {
                                const int32 Actual = Route->GetRoutePointCount();
                                if (Count.IsSet() && Count.GetValue() != Actual) return {};
                                Count = Actual;
                            }
                        }
                        return Count;
                    })
                    // 只有有效提交且点数真正改变时才开启事务。
                    .OnValueCommitted_Lambda([Routes](int32 Count, ETextCommit::Type Commit)
                    {
                        if (Commit == ETextCommit::OnCleared || !Routes.ContainsByPredicate([Count](const auto& WeakRoute)
                        {
                            const auto* Route = WeakRoute.Get();
                            return Route && Route->GetRoutePointCount() != Count;
                        })) return;
                        const FScopedTransaction Transaction(NSLOCTEXT("LxAIRouteDetails", "SetPointCount", "设置路径点数量"));
                        for (const auto& WeakRoute : Routes)
                            if (auto* Route = WeakRoute.Get()) Route->SetRoutePointCount(Count);
                    })
                ];
        }
    };
}

/** 注册玩法资产编辑器及玩法场景类型的详情面板。 */
class FLxMigratedEditorModule : public IModuleInterface
{
#if WITH_DEV_AUTOMATION_TESTS && ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION == 9
    /** 仅在开发自动化构建中兼容引擎自检的本地化输入。 */
    FLxSmokeTestLocalization SmokeTestLocalization;
#endif
    /** 保存注册对象，卸载模块时成对注销。 */
    TArray<TSharedPtr<IAssetTypeActions>> Actions;
public:
    /** 注册技能、职业、交互、任务和 AI 图，并为 AI 路线添加详情布局。 */
    virtual void StartupModule() override
    {
        Actions.Add(MakeShared<FLxAIBehaviorTreeAssetTypeActions>());
        Actions.Add(MakeShared<FLxInstantCombatAssetTypeActions>());
        Actions.Add(MakeShared<FLxNpcBehaviorAssetTypeActions>());
        Actions.Add(MakeShared<FLxTeammateAssetTypeActions>());
        Actions.Add(MakeShared<FLxSummonAssetTypeActions>());
        Actions.Add(MakeShared<FLxPerformanceAssetTypeActions>());
        Actions.Add(MakeShared<FLxInteractionTreeAssetTypeActions>());
        Actions.Add(MakeShared<FLxSkillFlowAssetTypeActions>());
        Actions.Add(MakeShared<FLxProfessionTreeAssetTypeActions>());
        Actions.Add(MakeShared<FLxQuestSeriesAssetTypeActions>());
        IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
        for (const auto& Action : Actions) Tools.RegisterAssetTypeActions(Action.ToSharedRef());
        auto& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
        Properties.RegisterCustomClassLayout(ALxLevelSettings::StaticClass()->GetFName(),
            FOnGetDetailCustomizationInstance::CreateLambda([] { return MakeShared<FLxLevelSettingsDetails>(); }));
        Properties.RegisterCustomClassLayout(
            ALxAIRouteActor::StaticClass()->GetFName(), FOnGetDetailCustomizationInstance::CreateStatic(&FLxAIRouteDetails::MakeInstance));
    }
    /** 编辑器关闭时释放类型注册。 */
    virtual void ShutdownModule() override
    {
        if (FAssetToolsModule* Module = FModuleManager::GetModulePtr<FAssetToolsModule>("AssetTools"))
            for (const auto& Action : Actions) Module->Get().UnregisterAssetTypeActions(Action.ToSharedRef());
        if (auto* Properties = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
        {
            Properties->UnregisterCustomClassLayout(ALxLevelSettings::StaticClass()->GetFName());
            Properties->UnregisterCustomClassLayout(ALxAIRouteActor::StaticClass()->GetFName());
        }
        Actions.Reset();
    }
};
IMPLEMENT_MODULE(FLxMigratedEditorModule, LxARPGEditor)
