#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "IPythonScriptPlugin.h"

namespace
{
/** 白石城外试验区生成面板。参数为世界坐标米数，可重用到其他已加载草坡。 */
class FMeadowSceneryEditor final : public IModuleInterface
{
    /** 默认布局种子。 */ int32 Seed=609317;
    /** 试验区中心横坐标，米。 */ double X=1120.00;
    /** 试验区中心纵坐标，米。 */ double Y=-2230.00;
    /** 试验区半宽，米。 */ double Half=235.00;
    /** 工具面板标识。 */ const FName TabName=TEXT("BCMeadowScenery");
    /** 从面板调用编辑器场景操作，错误写入输出日志。 */
    FReply Run(const FString& Op)
    {
        if(auto* P=IPythonScriptPlugin::Get())P->ExecPythonCommand(*FString::Printf(TEXT("import bc_scenery; bc_scenery.run('%s',%d,%.2f,%.2f,%.2f)"),*Op,Seed,X,Y,Half));
        return FReply::Handled();
    }
    /** 添加带中文标签和双位小数的坐标输入行。 */
    void Number(const TSharedRef<SVerticalBox>& V,const TCHAR* Label,double* Value)
    {
        V->AddSlot().AutoHeight().Padding(5)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(Label))]
            +SHorizontalBox::Slot().FillWidth(1)[SNew(SNumericEntryBox<double>).MinFractionalDigits(2).MaxFractionalDigits(2)
            .Value_Lambda([Value]{return TOptional<double>(*Value);}).OnValueCommitted_Lambda([Value](double N,ETextCommit::Type){*Value=N;})]];
    }
    /** 构建参数、生成和锁定操作面板。 */
    TSharedRef<SDockTab> Open(const FSpawnTabArgs&)
    {
        auto V=SNew(SVerticalBox);
        V->AddSlot().AutoHeight().Padding(5)[SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(TEXT("白石城外试验区 · 先生成预览，再保存景观与地表；选中组可锁定或重抽。")))];
        V->AddSlot().AutoHeight().Padding(5)[SNew(SHorizontalBox)+SHorizontalBox::Slot()[SNew(STextBlock).Text(FText::FromString(TEXT("随机种子")))]
            +SHorizontalBox::Slot()[SNew(SNumericEntryBox<int32>).Value_Lambda([this]{return TOptional<int32>(Seed);}).OnValueCommitted_Lambda([this](int32 N,ETextCommit::Type){Seed=N;})]];
        Number(V,TEXT("中心 X（米）"),&X);Number(V,TEXT("中心 Y（米）"),&Y);Number(V,TEXT("范围半宽（米）"),&Half);
        auto Button=[this,&V](const TCHAR* Label,const TCHAR* Action){V->AddSlot().AutoHeight().Padding(4)[SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda([this,A=FString(Action)]{return Run(A);})];};
        Button(TEXT("生成试验区预览"),TEXT("generate"));Button(TEXT("重抽选中景观"),TEXT("reroll"));Button(TEXT("锁定或解锁选中景观"),TEXT("lock"));Button(TEXT("刷新地表并保存"),TEXT("save"));
        return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SBox).MinDesiredWidth(300)[V]];
    }
    /** 在工具菜单中注册入口。 */
    void Menu()
    {
        FToolMenuOwnerScoped Owner(this);
        auto* M=UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
        M->FindOrAddSection(TEXT("BraveContinent")).AddMenuEntry(TEXT("MeadowScenery"),FText::FromString(TEXT("随机景观生成器")),FText::FromString(TEXT("打开草坡景观预设和种子面板")),FSlateIcon(),FUIAction(FExecuteAction::CreateLambda([this]{FGlobalTabmanager::Get()->TryInvokeTab(TabName);})));
    }
public:
    /** 注册工具面板和菜单。 */
    void StartupModule() override
    {
        if(IsRunningCommandlet())return;
        FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabName,FOnSpawnTab::CreateRaw(this,&FMeadowSceneryEditor::Open)).SetDisplayName(FText::FromString(TEXT("随机景观生成器"))).SetMenuType(ETabSpawnerMenuType::Hidden);
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FMeadowSceneryEditor::Menu));
    }
    /** 注销菜单与面板。 */
    void ShutdownModule() override
    {
        if(IsRunningCommandlet())return;
        UToolMenus::UnRegisterStartupCallback(this);UToolMenus::UnregisterOwner(this);FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabName);
    }
};
}
IMPLEMENT_MODULE(FMeadowSceneryEditor,MeadowSceneryEditor)
