#include "Modules/ModuleManager.h"
#if WITH_EDITOR
#include "PropertyEditorModule.h"
#include "IDetailCustomization.h"
#include "DetailLayoutBuilder.h"
#include "MixedForest.h"
#include "DetailCategoryBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
namespace
{
/** 在实例属性面板内只保留变换、景观参数、距离优化和编辑器操作。 */
class FMeadowSceneDetails final:public IDetailCustomization
{
public:
    /** 绘制前移除兼容用类型标识、组件引用及不适用的引擎分类。 */
    void CustomizeDetails(IDetailLayoutBuilder& Layout) override
    {
        TArray<TWeakObjectPtr<UObject>> Objects;
        Layout.GetObjectsBeingCustomized(Objects);
        if(Objects.Num()==1)
        {
            auto* Forest=Cast<AMixedForest>(Objects[0].Get());
            if(Forest && !Forest->IsTemplate())
            {
                auto& Cat=Layout.EditCategory(TEXT("树林"),FText::FromString(TEXT("树林")),ECategoryPriority::Important);
                const auto Seed=Layout.GetProperty(TEXT("LayoutSeed"),AMeadowRegion::StaticClass());
                Cat.AddProperty(Seed).DisplayName(FText::FromString(TEXT("分布种子")));
                Cat.AddProperty(Layout.GetProperty(TEXT("ForestDensity"),AMixedForest::StaticClass()));
                const auto Rows=Layout.GetProperty(TEXT("Rows"),AMixedForest::StaticClass());
                const auto Array=Rows->AsArray();
                uint32 Count=0;
                if(Array.IsValid() && Array->GetNumElements(Count)==FPropertyAccess::Success)
                {
                    Layout.HideProperty(Rows);
                    TWeakObjectPtr<AMixedForest> Weak=Forest;
                    for(uint32 I=0;I<Count && Forest->Rows.IsValidIndex(I);++I)
                    {
                        const auto Element=Array->GetElement(I);
                        const auto Enable=Element->GetChildHandle(TEXT("Enabled"));
                        const auto Weight=Element->GetChildHandle(TEXT("Rate"));
                        if(!Enable || !Weight) continue;
                        const FText Label=FText::FromString(Forest->Rows[I].Name);
                        Cat.AddCustomRow(Label)
                        .NameContent()[SNew(STextBlock).Text(Label).Font(IDetailLayoutBuilder::GetDetailFont())]
                        .ValueContent().MinDesiredWidth(200.f)
                        [SNew(SHorizontalBox)
                         +SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)[Enable->CreatePropertyValueWidget()]
                         +SHorizontalBox::Slot().FillWidth(1)[Weight->CreatePropertyValueWidget()]
                         +SHorizontalBox::Slot().AutoWidth().Padding(6,0,0,0)[SNew(STextBlock).ToolTipText(FText::FromString(TEXT("在所有启用且有模型的树种中所占的比例")))
                          .Text_Lambda([Weak,I]()
                          {
                              const auto* F=Weak.Get();
                              if(!F || !F->Rows.IsValidIndex(I)) return FText::GetEmpty();
                              const auto& Catalog=F->GetClass()->GetDefaultObject<AMixedForest>()->Species;
                              double Total=0.,Share=0.;
                              for(int32 J=0;J<F->Rows.Num();++J)
                              {
                                  const auto& R=F->Rows[J];
                                  if(!R.Enabled || R.Rate<=0 || !Catalog.IsValidIndex(J) || Catalog[J].Mesh.IsNull()) continue;
                                  Total+=R.Rate;if(J==int32(I)) Share=R.Rate;
                              }
                              return FText::FromString(FString::Printf(TEXT("%.1f%%"),Total>0?100.*Share/Total:0.));
                          })]];
                    }
                }
            }
        }
        for(FName N:{FName(TEXT("Kind")),FName(TEXT("RegionBounds")),FName(TEXT("Generator"))})Layout.HideProperty(N,AMeadowRegion::StaticClass());
        for(FName N:{FName(TEXT("Actor")),FName(TEXT("Replication")),FName(TEXT("Networking")),FName(TEXT("Input")),FName(TEXT("Rendering")),FName(TEXT("Physics")),FName(TEXT("Collision")),FName(TEXT("HLOD")),FName(TEXT("DataLayers")),FName(TEXT("WorldPartition")),FName(TEXT("ActorTick")),FName(TEXT("Cooking")),FName(TEXT("Navigation")),FName(TEXT("LOD")),FName(TEXT("AssetUserData"))})Layout.HideCategory(N);
    }
};
}
#endif
/** 注册景观共用细节面板；游戏端无需加载编辑器模块。 */
class FMeadowScenesModule final:public IModuleInterface
{
public:
    /** 在编辑器启动时注册定制。 */
    void StartupModule() override
    {
#if WITH_EDITOR
        if(!IsRunningCommandlet())
        {
            auto& P=FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
            P.RegisterCustomClassLayout(TEXT("MeadowSceneBase"),FOnGetDetailCustomizationInstance::CreateLambda([]{return MakeShared<FMeadowSceneDetails>();}));
            P.NotifyCustomizationModuleChanged();
        }
#endif
    }
    /** 卸载时解除定制。 */
    void ShutdownModule() override
    {
#if WITH_EDITOR
        if(auto* P=FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))P->UnregisterCustomClassLayout(TEXT("MeadowSceneBase"));
#endif
    }
};
IMPLEMENT_MODULE(FMeadowScenesModule,MeadowScenes)
