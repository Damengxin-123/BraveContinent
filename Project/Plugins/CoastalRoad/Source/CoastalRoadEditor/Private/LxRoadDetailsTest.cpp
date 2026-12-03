#if WITH_DEV_AUTOMATION_TESTS
#include "LxRoadSidewalkSettings.h"
#include "IDetailsView.h"
#include "IDetailTreeNode.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "LxPolylineRoadActor.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshRenderComponent.h"
#include "Components/SplineComponent.h"
#include "PropertyEditorModule.h"
#include "PropertyPath.h"
#include "Misc/AutomationTest.h"
#include "GameFramework/Actor.h"
#include "PreviewScene.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

/** 防止自定义布局在原生类或蓝图预设上丢失人行道开关及分侧尺寸。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxRoadDetailsTest,"BraveContinent.Road.SidewalkDetails",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 使用瞬态模板检查两个道路基类的真实细节行，保留预设默认值。 */
bool FLxRoadDetailsTest::RunTest(const FString&)
{
 auto& Module=FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
 FPreviewScene Scene(FPreviewScene::ConstructionValues().SetCreatePhysicsScene(false));
 FDetailsViewArgs Args;
 Args.bUpdatesFromSelection=false;
 const auto View=Module.CreateDetailView(Args);
 for(const TCHAR* Path:{TEXT("/Script/CoastalRoad.LxPolylineRoadActor"),TEXT("/Script/LxARPG.LxSplineRoadActor")})
 {
  UClass* Class=LoadClass<AActor>(nullptr,Path);
  if(!TestNotNull(TEXT("加载道路类型"),Class)) return false;
  FActorSpawnParameters Spawn;Spawn.ObjectFlags=RF_Transient;
  AActor* Road=Scene.GetWorld()->SpawnActor<AActor>(Class,FTransform::Identity,Spawn);
  if(!TestNotNull(TEXT("创建预览道路"),Road)) return false;
  auto* SidewalkProperty=FindFProperty<FStructProperty>(Class,TEXT("Sidewalk"));
  if(!TestNotNull(TEXT("人行道属性"),SidewalkProperty)) return false;
  auto* Settings=SidewalkProperty->ContainerPtrToValuePtr<FLxRoadSidewalkSettings>(Road);
  Settings->bEnabled=true;
  View->SetObject(Road,true);
  TMap<FName,int32> Counts;
  for(const FPropertyPath& Property:View->GetPropertiesInOrderDisplayed())
   if(FProperty* Leaf=Property.GetLeafMostProperty().Property.Get()) ++Counts.FindOrAdd(Leaf->GetFName());
  for(FName Name:{FName("bEnabled"),FName("LeftWidth"),FName("RightWidth"),FName("SidewalkMaterial"),FName("RoadWidth")})
   TestEqual(FString(Path)+TEXT(" 面板显示唯一属性 ")+Name.ToString(),Counts.FindRef(Name),1);
  TestFalse(TEXT("内部缓存默认隐藏"),Counts.Contains("RoadGeometryInputs"));
  TestFalse(TEXT("通用生成设置隐藏"),Counts.Contains("bEnableNanite"));
  TSharedPtr<SHorizontalBox> Actions;
  for(const auto& Group:View->GetRootTreeNodes())
  {
   if(Group->GetNodeName()!=FName(TEXT("道路路径"))) continue;
   TArray<TSharedRef<IDetailTreeNode>> Rows;
   Group->GetChildren(Rows);
   for(const auto& Row:Rows)
   {
    if(Row->GetNodeName()!=FName("RoadPointActions")) continue;
    auto Widget=Row->CreateNodeWidgets().WholeRowWidget;
    if(Widget && Widget->GetType()==FName("SHorizontalBox")) Actions=StaticCastSharedPtr<SHorizontalBox>(Widget);
   }
  }
  if(!TestTrue(TEXT("道路路径显示增减按钮"),Actions.IsValid() && Actions->NumSlots()==2)) return false;
  auto* Poly=Cast<ALxPolylineRoadActor>(Road);
  auto* Spline=Cast<USplineComponent>(Road->GetRootComponent());
  const auto Count=[&](){return Poly ? Poly->PointsMeters.Num() : Spline->GetNumberOfSplinePoints();};
  const auto Location=[&](int32 Index){return Poly ? Poly->PointsMeters[Index]*100. : Spline->GetLocationAtSplinePoint(Index,ESplineCoordinateSpace::Local);};
  const int32 Original=Count();
  const FVector End=Location(Original-1);
  StaticCastSharedRef<SButton>(Actions->GetSlot(0).GetWidget())->SimulateClick();
  TestEqual(TEXT("点击增加只追加一个点"),Count(),Original+1);
  if(Count()==Original+1) TestFalse(TEXT("新增点延伸末段"),Location(Original).Equals(End));
  StaticCastSharedRef<SButton>(Actions->GetSlot(1).GetWidget())->SimulateClick();
  TestEqual(TEXT("点击减少移除末点"),Count(),Original);
  TestTrue(TEXT("原末点位置保留"),Location(Original-1).Equals(End));
 }
 View->SetObject(nullptr);
 return true;
}

/** 验证拖动中段时远段保持不动，圆角接缝和整路重新求解结果一致。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxLocalRoadDragTest,"BraveContinent.Road.LocalTerrainDrag",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 使用临时预览世界比较每段路面的边界，不修改项目关卡。 */
bool FLxLocalRoadDragTest::RunTest(const FString&)
{
 FPreviewScene Scene(FPreviewScene::ConstructionValues().SetCreatePhysicsScene(false));
 FActorSpawnParameters Spawn;Spawn.ObjectFlags=RF_Transient;
 auto* Road=Scene.GetWorld()->SpawnActor<ALxPolylineRoadActor>(ALxPolylineRoadActor::StaticClass(),FTransform::Identity,Spawn);
 if(!TestNotNull(TEXT("临时道路"),Road)) return false;
 Road->bFollowTerrain=true;Road->bAutoBridge=false;Road->PointCount=16;
 Road->PointsMeters.Reset();
 for(int32 I=0;I<Road->PointCount;++I) Road->PointsMeters.Emplace(I*12.,0.,0.);
 Road->UpdateLiveRoad();
 /** 按沿路位置收集临时预览组件的包围盒。 */
 const auto Capture=[Road]()
 {
  TArray<FBox> Boxes;
  TInlineComponentArray<UPrimitiveComponent*> Parts(Road);
  for(UPrimitiveComponent* Part:Parts)
   if(Part!=Road->RoadMesh && Part->HasAnyFlags(RF_Transient) && Part->IsA(Road->RoadMesh->GetClass()))
    Boxes.Add(Part->CalcBounds(Part->GetComponentTransform()).GetBox());
  Boxes.Sort([](const FBox& A,const FBox& B){return A.GetCenter().X<B.GetCenter().X;});
  return Boxes;
 };
 const auto Initial=Capture();
 Road->MoveTerrainHandle(8,FVector(96.,4.,1.));Road->UpdateLiveRoad(nullptr,8);
 const auto Local=Capture();
 Road->RoadMesh->SetVisibility(false);
 Road->OptimizedMesh->SetVisibility(false);
 Road->EndLiveRoad();
 TestTrue(TEXT("结束拖动恢复原路面显示"),Road->RoadMesh->IsVisible() || Road->OptimizedMesh->IsVisible());
 Road->RoadMesh->SetVisibility(false);
 Road->OptimizedMesh->SetVisibility(false);
 Road->OptimizedMesh->AcceptUnchangedSource();
 TestTrue(TEXT("复用几何也恢复路面显示"),Road->RoadMesh->IsVisible() || Road->OptimizedMesh->IsVisible());
 Road->UpdateLiveRoad();
 const auto Full=Capture();
 if(!TestEqual(TEXT("十五段预览"),Local.Num(),15) || Initial.Num()!=Local.Num() || Full.Num()!=Local.Num()) return false;
 TestTrue(TEXT("远端保持原位"),Initial[0].Equals(Local[0],.001));
 TestFalse(TEXT("前一段随手柄变化"),Initial[7].Equals(Local[7],.001));
 for(int32 I=0;I<Local.Num();++I)
  TestTrue(FString::Printf(TEXT("第%d段与完整求解吻合"),I),Local[I].Equals(Full[I],.01));
 return true;
}
#endif
