#include "Modules/ModuleManager.h"
#include "LxPolylineRoadVisualizer.h"
#include "LxPolylineRoadActor.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshBuild.h"
#include "UnrealEdGlobals.h"
#include "Editor/UnrealEdEngine.h"
#include "UObject/ObjectSaveContext.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "IDetailCustomization.h"
#include "IDetailPropertyRow.h"
#include "IPropertyTypeCustomization.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Components/SplineComponent.h"
#include "ComponentVisualizer.h"
#include "ScopedTransaction.h"
#include "IPropertyUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"

namespace
{
/** 仅在面板边界转换单位，旧预设、蓝图和共享连接仍复用原属性及撤销记录。 */
void ShowMeters(IDetailPropertyRow& Row,const TSharedRef<IPropertyHandle>& Handle,float StoragePerMeter)
{
    const float Minimum=FCString::Atof(*Handle->GetMetaData(TEXT("ClampMin")))/StoragePerMeter;
    auto Format=MakeShared<TDefaultNumericTypeInterface<float>>();
    Format->SetMinFractionalDigits(2);
    Format->SetMaxFractionalDigits(2);
    FString Label=Handle->GetPropertyDisplayName().ToString();
    if(!Label.Contains(TEXT("米"))) Label+=TEXT("（米）");
    Row.CustomWidget().NameContent()[Handle->CreatePropertyNameWidget(FText::FromString(Label))]
    .ValueContent().MinDesiredWidth(125.f)
    [
        SNew(SNumericEntryBox<float>).Font(IDetailLayoutBuilder::GetDetailFont())
        .TypeInterface(Format).MinValue(Minimum).Delta(.01f).AllowSpin(true)
        .Value_Lambda([Handle,StoragePerMeter]() -> TOptional<float>
        {
            float Stored;
            if(Handle->GetValue(Stored)==FPropertyAccess::Success) return Stored/StoragePerMeter;
            return {};
        })
        .OnBeginSliderMovement_Lambda([]{GEditor->BeginTransaction(NSLOCTEXT("CoastalRoad","RoadWidthEdit","调整道路尺寸"));})
        .OnValueChanged_Lambda([Handle,StoragePerMeter](float Value)
        {
            if(GEditor->IsTransactionActive())
                Handle->SetValue(FMath::RoundToFloat(Value*100.f)*.01f*StoragePerMeter,EPropertyValueSetFlags::InteractiveChange);
        })
        .OnEndSliderMovement_Lambda([Handle,StoragePerMeter](float Value)
        {
            Handle->SetValue(FMath::RoundToFloat(Value*100.f)*.01f*StoragePerMeter);
            GEditor->EndTransaction();
        })
        .OnValueCommitted_Lambda([Handle,StoragePerMeter](float Value,ETextCommit::Type)
        {
            Handle->SetValue(FMath::RoundToFloat(Value*100.f)*.01f*StoragePerMeter);
        })
    ];
}

/** 判断所选道路能否统一增减一次；折线路径沿用原有数量上限。 */
bool CanChangeRoadPoints(const TArray<TWeakObjectPtr<UObject>>& Objects,bool bAdd)
{
    if(Objects.IsEmpty()) return false;
    for(const auto& Object:Objects)
    {
        const AActor* Actor=Cast<AActor>(Object.Get());
        if(!Actor || LxGeneratedMeshBuild::IsAssemblyLevelInstance(Actor)) return false;
        if(const auto* Road=Cast<ALxPolylineRoadActor>(Actor))
        {
            if(bAdd ? Road->PointCount>=128 : Road->PointCount<=2) return false;
        }
        else
        {
            const auto* Spline=Cast<USplineComponent>(Actor->GetRootComponent());
            if(!Spline || (!bAdd && Spline->GetNumberOfSplinePoints()<=(Spline->IsClosedLoop() ? 3 : 2))) return false;
        }
    }
    return true;
}

/** 开放样条按末段间距延伸，闭合样条在回到起点的最后一段中间加点。 */
void AppendRoadSplinePoint(USplineComponent& Spline)
{
    const int32 Last=Spline.GetNumberOfSplinePoints()-1;
    constexpr auto Space=ESplineCoordinateSpace::Local;
    if(Last<0) { Spline.AddSplinePoint(FVector::ZeroVector,Space); return; }
    FSplinePoint Point=Spline.GetSplinePointAt(Last,Space);
    Point.InputKey+=1.f;
    if(Spline.IsClosedLoop() && Last>0)
    {
        const float Mid=(Spline.GetDistanceAlongSplineAtSplinePoint(Last)+Spline.GetSplineLength())*.5f;
        Point.Position=Spline.GetLocationAtDistanceAlongSpline(Mid,Space);
    }
    else
    {
        const FVector Chord=Last>0 ? Point.Position-Spline.GetLocationAtSplinePoint(Last-1,Space) : FVector::ZeroVector;
        FVector Direction=Spline.GetDirectionAtSplinePoint(Last,Space);
        if(Direction.IsNearlyZero()) Direction=Chord.GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
        Point.Position+=Direction*(Chord.IsNearlyZero() ? 600. : Chord.Length());
    }
    Spline.AddPoint(Point);
}

/** 使用原生属性通知与事务同步构造脚本、视口手柄及相邻路面。 */
void ChangeRoadPoints(const TArray<TWeakObjectPtr<UObject>>& Objects,bool bAdd)
{
    if(!CanChangeRoadPoints(Objects,bAdd)) return;
    const FScopedTransaction Transaction(bAdd ? NSLOCTEXT("CoastalRoad","AddPoint","增加一个控制点")
                                             : NSLOCTEXT("CoastalRoad","RemovePoint","减少一个控制点"));
    for(const auto& Object:Objects)
    {
        auto* Actor=CastChecked<AActor>(Object.Get());
        Actor->Modify();
        if(auto* Road=Cast<ALxPolylineRoadActor>(Actor))
        {
            FProperty* Count=FindFProperty<FProperty>(Road->StaticClass(),GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,PointCount));
            Road->PreEditChange(Count);
            Road->PointCount+=bAdd ? 1 : -1;
            FPropertyChangedEvent Event(Count,EPropertyChangeType::ValueSet);
            Road->PostEditChangeProperty(Event);
        }
        else
        {
            auto* Spline=CastChecked<USplineComponent>(Actor->GetRootComponent());
            Spline->Modify();
            if(bAdd) AppendRoadSplinePoint(*Spline);
            else Spline->RemoveSplinePoint(Spline->GetNumberOfSplinePoints()-1);
            Spline->bSplineHasBeenEdited=true;
            TArray<FProperty*> Properties;
            for(FName Name:USplineComponent::GetSplinePropertyNames())
                Properties.Add(FindFProperty<FProperty>(USplineComponent::StaticClass(),Name));
            FComponentVisualizer::NotifyPropertiesModified(Spline,Properties);
            if(!Actor->IsTemplate()) Actor->PostEditMove(true);
        }
        if(Actor->IsTemplate())
            if(auto* Blueprint=Cast<UBlueprint>(Actor->GetClass()->ClassGeneratedBy))
                FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    }
    GEditor->RedrawLevelEditingViewports();
}

/** 两个末端编辑按钮共享选择对象、边界检查及撤销行为。 */
void AddPointButtons(IDetailLayoutBuilder& Builder)
{
    TArray<TWeakObjectPtr<UObject>> Objects;
    Builder.GetObjectsBeingCustomized(Objects);
    auto Buttons=SNew(SHorizontalBox);
    for(bool bAdd:{true,false})
    {
        Buttons->AddSlot().AutoWidth().Padding(0,0,4,0)
        [
            SNew(SButton)
            .Text(bAdd ? NSLOCTEXT("CoastalRoad","AddPoint","增加一个控制点") : NSLOCTEXT("CoastalRoad","RemovePoint","减少一个控制点"))
            .ToolTipText(bAdd ? NSLOCTEXT("CoastalRoad","AddPointTip","在道路路径末端增加一个控制点。")
                              : NSLOCTEXT("CoastalRoad","RemovePointTip","移除道路路径的最后一个控制点。"))
            .IsEnabled_Lambda([Objects,bAdd]{return CanChangeRoadPoints(Objects,bAdd);})
            .OnClicked_Lambda([Objects,bAdd,Utilities=Builder.GetPropertyUtilities()]
            {
                ChangeRoadPoints(Objects,bAdd);
                Utilities->RequestRefresh();
                return FReply::Handled();
            })
        ];
    }
    Builder.EditCategory(TEXT("道路路径")).AddCustomRow(NSLOCTEXT("CoastalRoad","PointActions","增加一个控制点 减少一个控制点"))
        .RowTag("RoadPointActions").WholeRowContent()[Buttons];
}

/** 两种道路共用路径、铺面、步道和连接布局，派生海堤自己的参数保留原组。 */
class FRoadDetails final : public IDetailCustomization
{
public:
    /** 按制作顺序排列常用参数，仅把生成器的内部组件及缓存从面板移除。 */
    void CustomizeDetails(IDetailLayoutBuilder& Builder) override
    {
        const auto Add=[&](const TCHAR* Category,int32 Order,std::initializer_list<const TCHAR*> Names)
        {
            auto& Group=Builder.EditCategory(Category);
            Group.SetSortOrder(Order);
            for(const TCHAR* Name:Names)
            {
                if(!FindFProperty<FProperty>(Builder.GetBaseClass(),Name)) continue;
                auto Handle=Builder.GetProperty(Name);
                if(!Handle->IsValidHandle()) continue;
                auto& Row=Group.AddProperty(Handle);
                const FString Unit=Handle->GetMetaData(TEXT("Units"));
                if(Unit==TEXT("cm") || Unit==TEXT("m")) ShowMeters(Row,Handle,Unit==TEXT("cm") ? 100.f : 1.f);
            }
        };
        AddPointButtons(Builder);
        Add(TEXT("道路路径"),1,{TEXT("RoadSpline"),TEXT("PointCount"),TEXT("PointsMeters"),TEXT("NewPointSpacing"),TEXT("CornerSmoothing")});
        if(Builder.GetBaseClass()->IsChildOf(ALxPolylineRoadActor::StaticClass()))
            Add(TEXT("道路路径"),1,{TEXT("bFollowTerrain"),TEXT("TerrainSmoothingDistance"),TEXT("bAutoBridge"),TEXT("BridgeMinDepth"),TEXT("BridgeMinLength")});
        Add(TEXT("路面"),2,{TEXT("RoadWidth"),TEXT("RoadDepth"),TEXT("RoadMaterial")});
        if(Builder.GetBaseClass()->IsChildOf(ALxPolylineRoadActor::StaticClass()))
        {
            auto Lamps=Builder.GetProperty(TEXT("LampSettings"));
            Builder.HideProperty(Lamps);
            auto& LampGroup=Builder.EditCategory(TEXT("路灯"));
            LampGroup.SetSortOrder(4);
            LampGroup.AddProperty(Lamps->GetChildHandle(TEXT("Side")));
            auto Spacing=Lamps->GetChildHandle(TEXT("Spacing")).ToSharedRef();
            ShowMeters(LampGroup.AddProperty(Spacing),Spacing,1.f);
            LampGroup.AddProperty(Lamps->GetChildHandle(TEXT("Kind")));
        }
        auto Walk=Builder.GetProperty(TEXT("Sidewalk"));
        Builder.HideProperty(Walk);
        auto& WalkGroup=Builder.EditCategory(TEXT("人行道"));
        WalkGroup.SetSortOrder(3);
        auto Enabled=Walk->GetChildHandle(TEXT("bEnabled"));
        if(Enabled)
        {
            WalkGroup.AddProperty(Enabled);
            const auto Visibility=[Enabled]
            {
                bool Value=false;
                return Enabled->GetValue(Value)==FPropertyAccess::Success && !Value ? EVisibility::Collapsed : EVisibility::Visible;
            };
            for(const TCHAR* Name:{TEXT("LeftWidth"),TEXT("RightWidth")})
            {
                auto Width=Walk->GetChildHandle(Name);
                if(!Width) continue;
                auto& Row=WalkGroup.AddProperty(Width).Visibility(TAttribute<EVisibility>::CreateLambda(Visibility));
                ShowMeters(Row,Width.ToSharedRef(),1.f);
            }
            WalkGroup.AddProperty(Builder.GetProperty(TEXT("SidewalkMaterial"))).Visibility(TAttribute<EVisibility>::CreateLambda(Visibility));
        }
        Add(TEXT("路缘石"),4,{TEXT("bGenerateCurb"),TEXT("bLeftCurb"),TEXT("bRightCurb"),TEXT("CurbWidth"),TEXT("CurbHeight"),TEXT("CurbBevel"),TEXT("CurbMaterial"),TEXT("bCapEnds"),TEXT("bStartCurb"),TEXT("StartCurbRadius"),TEXT("bEndCurb"),TEXT("EndCurbRadius")});
        Add(TEXT("道路连接"),5,{TEXT("bAutoConnect"),TEXT("ConnectDistance"),TEXT("AutoConnectDistance"),TEXT("ConnectHeight"),TEXT("AutoConnectHeight"),TEXT("JunctionSmoothing"),TEXT("RoadConnections"),TEXT("ConnectionDiagnostic")});
        Add(TEXT("路面"),2,{TEXT("RoadTextureSize"),TEXT("TextureOffset"),TEXT("bEnableCollision"),TEXT("GenerationDiagnostic")});
        Add(TEXT("道路路径"),1,{TEXT("SampleSpacing")});
        Add(TEXT("路缘石"),4,{TEXT("CurbTextureSize")});
        // 海堤另有专用构造参数，白名单只应用到两种道路及其蓝图预设。
        UClass* Native=Builder.GetBaseClass();
        while(Native && !Native->HasAnyClassFlags(CLASS_Native)) Native=Native->GetSuperClass();
        if(Native && (Native==ALxPolylineRoadActor::StaticClass() || Native->GetFName()==FName("LxSplineRoadActor")))
        {
            static const TSet<FName> RoadGroups={TEXT("道路路径"),TEXT("路面"),TEXT("人行道"),TEXT("路缘石"),TEXT("道路连接"),TEXT("路灯")};
            TArray<FName> Categories;
            Builder.GetCategoryNames(Categories);
            for(FName Category:Categories)
            {
                FString Root=Category.ToString(),Child;
                FString Parent;
                if(Root.Split(TEXT("|"),&Parent,&Child)) Root=Parent;
                if(!RoadGroups.Contains(FName(*Root))) Builder.HideCategory(FName(*Root));
            }
            // Actor 的自定义布局也会在后续阶段添加变换等分类。
            Builder.SortCategories([](const TMap<FName,IDetailCategoryBuilder*>& All)
            {
                for(const auto& Entry:All)
                    if(!RoadGroups.Contains(Entry.Key)) Entry.Value->SetCategoryVisibility(false);
            });
        }
    }
};

/** 样条连接列表沿用道路主面板的米制输入及共享参数同步。 */
class FRoadConnectionDetails final : public IPropertyTypeCustomization
{
public:
    /** 保留每项的道路名称与折叠入口。 */
    void CustomizeHeader(TSharedRef<IPropertyHandle> Handle,FDetailWidgetRow& Row,IPropertyTypeCustomizationUtils&) override
    {
        Row.NameContent()[Handle->CreatePropertyNameWidget()].ValueContent()[Handle->CreatePropertyValueWidget()];
    }
    /** 直接编辑原连接结构的子属性，保持多选与事务通知。 */
    void CustomizeChildren(TSharedRef<IPropertyHandle> Handle,IDetailChildrenBuilder& Children,IPropertyTypeCustomizationUtils&) override
    {
        uint32 Count=0; Handle->GetNumChildren(Count);
        for(uint32 I=0;I<Count;++I)
        {
            auto Child=Handle->GetChildHandle(I);
            if(!Child || !Child->GetProperty()->HasAnyPropertyFlags(CPF_Edit)) continue;
            auto& Row=Children.AddProperty(Child.ToSharedRef());
            if(Child->GetMetaData(TEXT("Units"))==TEXT("cm")) ShowMeters(Row,Child.ToSharedRef(),100.f);
        }
    }
};
}
/** 注册道路手柄，并在编辑器保存和运行前补齐正式几何。 */
class FCoastalRoadEditor : public IModuleInterface
{
    /** 资产工厂完成初始放置的通知句柄。 */
    FDelegateHandle PlacedHandle;
    /** 从内容浏览器拖入视口后的通知句柄。 */
    FDelegateHandle DroppedHandle;
    /** 注册编辑器回调。 */
    void StartupModule() override
    {
        auto& Properties=FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
        for(FName Name:{FName("LxPolylineRoadActor"),FName("LxSplineRoadActor")})
            Properties.RegisterCustomClassLayout(Name,FOnGetDetailCustomizationInstance::CreateLambda([]{return MakeShared<FRoadDetails>();}));
        Properties.RegisterCustomPropertyTypeLayout("LxRoadConnectionSettings",FOnGetPropertyTypeCustomizationInstance::CreateLambda([]{return MakeShared<FRoadConnectionDetails>();}));
        if(GUnrealEd) GUnrealEd->RegisterComponentVisualizer(ULxPolylineRoadHandleComponent::StaticClass()->GetFName(), MakeShared<FLxPolylineRoadVisualizer>());
        PlacedHandle=FEditorDelegates::OnNewActorsPlaced.AddLambda([](UObject*,const TArray<AActor*>& Actors){FinishRoadPlacement(Actors);});
        DroppedHandle=FEditorDelegates::OnNewActorsDropped.AddLambda([](const TArray<UObject*>&,const TArray<AActor*>& Actors){FinishRoadPlacement(Actors);});
        FEditorDelegates::PreSaveWorldWithContext.AddRaw(this,&FCoastalRoadEditor::BeforeSave);
        FEditorDelegates::PreBeginPIE.AddRaw(this,&FCoastalRoadEditor::BeforePlay);
    }
    /** 放置和拖放完成时清除工厂预览高度，实际落点由下一次道路求解读取。 */
    static void FinishRoadPlacement(const TArray<AActor*>& Actors)
    {
        for(AActor* Actor:Actors)
            if(auto* Road=Cast<ALxPolylineRoadActor>(Actor)) Road->FinishTerrainPlacement();
    }
    /** 保存前构建。 */
    void BeforeSave(UWorld* World,FObjectPreSaveContext Context) { if(!Context.IsCooking()) LxGeneratedMeshBuild::PrepareWorld(World); }
    /** 游戏预览前构建。 */
    void BeforePlay(bool) { if(GEditor) LxGeneratedMeshBuild::PrepareWorld(GEditor->GetEditorWorldContext().World(),true); }
    /** 解除回调和可视化器。 */
    void ShutdownModule() override
    {
        if(auto* Properties=FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
        {
            Properties->UnregisterCustomClassLayout("LxPolylineRoadActor");
            Properties->UnregisterCustomClassLayout("LxSplineRoadActor");
            Properties->UnregisterCustomPropertyTypeLayout("LxRoadConnectionSettings");
        }
        FEditorDelegates::OnNewActorsPlaced.Remove(PlacedHandle);
        FEditorDelegates::OnNewActorsDropped.Remove(DroppedHandle);
        FEditorDelegates::PreSaveWorldWithContext.RemoveAll(this);
        FEditorDelegates::PreBeginPIE.RemoveAll(this);
        if(GUnrealEd) GUnrealEd->UnregisterComponentVisualizer(ULxPolylineRoadHandleComponent::StaticClass()->GetFName());
    }
};
IMPLEMENT_MODULE(FCoastalRoadEditor, CoastalRoadEditor)
