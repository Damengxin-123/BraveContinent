#include "TerrainSurfaceEditor.h"
#include "Landscape.h"
#include "LandscapeLayerInfoObject.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/Selection.h"
#include "DetailLayoutBuilder.h"
#include "DetailCategoryBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "IDetailCustomization.h"
#include "PropertyEditorModule.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/Texture2D.h"
#include "ScopedTransaction.h"

namespace
{
/** 为手刷层登记目标，仅补充缺少的数据。 */
void SyncTargets(UTerrainSurfaceMaterial* Asset, ALandscape* Landscape)
{
    TArray<FName> Names;
    if (Asset->bGroupedLayers)
    {
        if (!Asset->CheckLayerSettings().IsEmpty()) return;
        for (const auto& P : Asset->PaintLayers)
            if (P.bEnabled) Names.Add(P.Name);
    }
    else
    {
        for (const auto& Layer : Asset->Layers)
            if (Layer.Rule==ETerrainCoverage::Paint && !Layer.PaintName.IsNone()) Names.AddUnique(Layer.PaintName);
    }
    for (const FName PaintName : Names)
    {
        const auto* Existing=Landscape->GetTargetLayers().Find(PaintName);
        if (Existing && Existing->LayerInfoObj && Existing->LayerInfoObj->GetOuter()!=Asset) continue;
        const FName Name(*FString::Printf(TEXT("Paint_%08x"),GetTypeHash(PaintName.ToString())));
        auto* Info=FindObject<ULandscapeLayerInfoObject>(Landscape,*Name.ToString());
        if (!Info)
        {
            // 目标层由地形持有，保存地图时一并保存并随地形复制。
            Info=NewObject<ULandscapeLayerInfoObject>(Landscape,Name,RF_Public|RF_Transactional);
            Info->SetLayerName(PaintName,false);
        }
        Landscape->Modify();
        if (Existing) Landscape->UpdateTargetLayer(PaintName,FLandscapeTargetLayerSettings(Info));
        else Landscape->AddTargetLayer(PaintName,FLandscapeTargetLayerSettings(Info));
    }
}

/** 专用属性面板仅展示地表配置与关卡操作。 */
class FSurfaceDetails final : public IDetailCustomization
{
public:
    /** 过滤引擎默认属性并提供地形应用操作。 */
    virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
    {
        TArray<FName> Categories;
        Builder.GetCategoryNames(Categories);

        TArray<TWeakObjectPtr<UObject>> Objects;
        Builder.GetObjectsBeingCustomized(Objects);
        if (Objects.Num()!=1) return;
        TWeakObjectPtr<UTerrainSurfaceMaterial> Asset=Cast<UTerrainSurfaceMaterial>(Objects[0].Get());
        if (!Asset.IsValid()) return;
        for (FName Category : Categories)
        {
            const bool bGroup=Category==TEXT("高度自动匹配") || Category==TEXT("坡度自动匹配") || Category==TEXT("普通层");
            if (!(Asset->bGroupedLayers ? bGroup : Category==TEXT("地形配置"))) Builder.HideCategory(Category);
        }
        const FName Actions=Asset->bGroupedLayers ? FName(TEXT("普通层")) : FName(TEXT("地形配置"));
        if (Asset->bGroupedLayers)
        {
            Builder.EditCategory(TEXT("高度自动匹配")).SetSortOrder(0);
            Builder.EditCategory(TEXT("坡度自动匹配")).SetSortOrder(1);
            Builder.EditCategory(TEXT("普通层")).SetSortOrder(2);
            Builder.EditCategory(Actions).AddCustomRow(FText::FromString(TEXT("配置检查")))
            .WholeRowContent()[SNew(STextBlock).AutoWrapText(true)
                .Text_Lambda([Asset]()
                {
                    if (!Asset.IsValid()) return FText::GetEmpty();
                    const FString Errors=Asset->CheckLayerSettings();
                    return FText::FromString(Errors.IsEmpty() ? TEXT("配置检查通过") : Errors);
                })];
        }
        // 复用属性面板的数值框、颜色选择器和撤销机制，显示已导入的函数参数。
        auto AddFunctionValues=[&Builder](FName ArrayName,const auto& Entries)
        {
            auto Array=Builder.GetProperty(ArrayName,UMaterialInstance::StaticClass());
            for (int32 Index=0; Index<Entries.Num(); ++Index)
            {
                const FString Label=Entries[Index].ParameterInfo.Name.ToString();
                if (Label.StartsWith(TEXT("地表_"))) continue;
                auto Element=Array->GetChildHandle(Index);
                auto Value=Element ? Element->GetChildHandle(TEXT("ParameterValue")) : nullptr;
                if (Value && Value->IsValidHandle())
                    Builder.EditCategory(TEXT("地表外观")).AddProperty(Value.ToSharedRef()).DisplayName(FText::FromString(Label));
            }
        };
        if (!Asset->bGroupedLayers)
        {
            AddFunctionValues(TEXT("ScalarParameterValues"),Asset->ScalarParameterValues);
            AddFunctionValues(TEXT("VectorParameterValues"),Asset->VectorParameterValues);
        }
        Builder.EditCategory(Actions).AddCustomRow(FText::FromString(TEXT("应用到选中地形")))
        .WholeRowContent()[SNew(SButton)
            .Text(FText::FromString(TEXT("应用到选中地形")))
            .IsEnabled_Lambda([Asset]{return Asset.IsValid() && (!Asset->bGroupedLayers || Asset->CheckLayerSettings().IsEmpty()) && GEditor && GEditor->GetSelectedActors()->GetTop<ALandscape>();})
            .OnClicked_Lambda([Asset]{
                const FScopedTransaction Transaction(NSLOCTEXT("TerrainSurface","Apply","应用地形材质"));
                UTerrainSurfaceEditing::ApplyToLandscape(Asset.Get(), GEditor->GetSelectedActors()->GetTop<ALandscape>());
                return FReply::Handled();
            })];
    }
};

/** 安装属性编辑布局及配置同步回调。 */
class FSurfaceEditorModule final : public IModuleInterface
{
    /** 防止生成的材质更新再次触发配置应用。 */
    bool bUpdating=false;
    /** 收集已提交的配置修改和关卡材质赋值。 */
    void OnChanged(UObject* Object,FPropertyChangedEvent& Event)
    {
        if (bUpdating || !Object || Object->HasAnyFlags(RF_ClassDefaultObject|RF_ArchetypeObject) ||
            (Event.ChangeType & EPropertyChangeType::Interactive)) return;
        TGuardValue<bool> Guard(bUpdating,true);
        if (auto* A=Cast<UTerrainSurfaceMaterial>(Object))
        {
            if (Event.MemberProperty && Event.MemberProperty->GetOwnerStruct()==UTerrainSurfaceMaterial::StaticClass())
                UTerrainSurfaceEditing::Rebuild(A);
        }
        else if (auto* Landscape=Cast<ALandscape>(Object))
        {
            if (Event.GetMemberPropertyName()==GET_MEMBER_NAME_CHECKED(ALandscapeProxy,LandscapeMaterial))
                if (auto* Asset=Cast<UTerrainSurfaceMaterial>(Landscape->LandscapeMaterial)) SyncTargets(Asset,Landscape);
        }
    }
public:
    /** 注册专用编辑布局。 */
    virtual void StartupModule() override
    {
        FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor")
            .RegisterCustomClassLayout("TerrainSurfaceMaterial",FOnGetDetailCustomizationInstance::CreateLambda([]{return MakeShared<FSurfaceDetails>();}));
        FCoreUObjectDelegates::OnObjectPropertyChanged.AddRaw(this,&FSurfaceEditorModule::OnChanged);
    }
    /** 清理模块回调和布局。 */
    virtual void ShutdownModule() override
    {
        FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
        if (auto* Module=FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
            Module->UnregisterCustomClassLayout("TerrainSurfaceMaterial");
    }
};
}
IMPLEMENT_MODULE(FSurfaceEditorModule,TerrainSurfaceEditor)

UTerrainSurfaceFactory::UTerrainSurfaceFactory()
{
    SupportedClass=UTerrainSurfaceMaterial::StaticClass();
    bCreateNew=true;
    bEditAfterNew=true;
}

UObject* UTerrainSurfaceFactory::FactoryCreateNew(UClass* Class,UObject* Outer,FName Name,EObjectFlags Flags,UObject*,FFeedbackContext*)
{
    auto* Asset=NewObject<UTerrainSurfaceMaterial>(Outer,Class,Name,Flags|RF_Transactional);
    Asset->bGroupedLayers=true;
    auto& Base=Asset->PaintLayers.AddDefaulted_GetRef();
    Base.Name=TEXT("基础地表");
    Base.ColorMap=LoadObject<UTexture2D>(nullptr,TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
    Asset->BasePaintLayer=Base.Name;
    UTerrainSurfaceEditing::Rebuild(Asset);
    return Asset;
}

void RefreshSurfaceLandscapes(UTerrainSurfaceMaterial* Asset)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!World) return;
    for (TActorIterator<ALandscape> It(World); It; ++It)
        if (It->LandscapeMaterial==Asset)
        {
            SyncTargets(Asset,*It);
            It->FlushGrassComponents();
        }
}

bool UTerrainSurfaceEditing::ApplyToLandscape(UTerrainSurfaceMaterial* Material, ALandscape* Landscape)
{
    if (!Material || !Landscape || (Material->bGroupedLayers && !Material->CheckLayerSettings().IsEmpty())) return false;
    if (Landscape->LandscapeMaterial!=Material)
    {
        auto* Prop=ALandscapeProxy::StaticClass()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(ALandscapeProxy,LandscapeMaterial));
        Landscape->Modify();
        Landscape->PreEditChange(Prop);
        Landscape->LandscapeMaterial=Material;
        FPropertyChangedEvent Event(Prop);
        Landscape->PostEditChangeProperty(Event);
    }
    SyncTargets(Material,Landscape);
    Landscape->FlushGrassComponents();
    return true;
}
