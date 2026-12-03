#include "LxPolylineRoadVisualizer.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshBuild.h"
#include "LxPolylineRoadActor.h"
#include "EditorViewportClient.h"
#include "Editor.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Misc/ITransaction.h"
#include "SceneManagement.h"
#include "UObject/UnrealType.h"

/** 携带折线控制点下标的命中代理。 */
struct HLxPolylinePointProxy final : HComponentVisProxy
{
 DECLARE_HIT_PROXY();
 /** 被选中的控制点下标。 */
 int32 Index;
 /** 优先于道路网格拾取红色控制点。 */
 HLxPolylinePointProxy(const UActorComponent* Component,int32 InIndex):HComponentVisProxy(Component,HPP_Foreground),Index(InIndex) {}
};
IMPLEMENT_HIT_PROXY(HLxPolylinePointProxy,HComponentVisProxy);

void FLxPolylineRoadVisualizer::DrawVisualization(const UActorComponent* Component,const FSceneView* View,FPrimitiveDrawInterface* PDI)
{
    // 关卡组合的内部手柄只在资产制作视口中开放。
    if (Component && LxGeneratedMeshBuild::IsAssemblyLevelInstance(Component->GetOwner())) return;
 const auto* A=Component?Cast<ALxPolylineRoadActor>(Component->GetOwner()):nullptr;if(!A || A->IsTemplate()) return;
 // 中心线先绘制，控制点统一最后绘制，交叉折线不能覆盖控制点的命中区域。
 for(int32 I=1;I<A->PointsMeters.Num();++I)
  PDI->DrawLine(A->GetRoadHandleLocation(I-1),A->GetRoadHandleLocation(I),FLinearColor::Red,SDPG_Foreground,3.f);
 for(int32 I=0;I<A->PointsMeters.Num();++I)
 {
  const FVector P=A->GetRoadHandleLocation(I);
  PDI->SetHitProxy(new HLxPolylinePointProxy(Component,I));
  PDI->DrawPoint(P,FLinearColor::Red,PointIndex==I && Edited.GetComponent()==Component?26.f:22.f,SDPG_Foreground);
  PDI->SetHitProxy(nullptr);
 }
}
bool FLxPolylineRoadVisualizer::SelectPoint(const UActorComponent* Component,int32 Index)
{
    // 关卡组合的内部手柄只在资产制作视口中开放。
    if (Component && LxGeneratedMeshBuild::IsAssemblyLevelInstance(Component->GetOwner())) return false;
 const auto* A=Component?Cast<ALxPolylineRoadActor>(Component->GetOwner()):nullptr;
 if(!A || !A->PointsMeters.IsValidIndex(Index)) return false;
 EndEditing();Edited=FComponentPropertyPath(Component);PointIndex=Index;
 if(A->bFollowTerrain) PlacementTicker=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this,&FLxPolylineRoadVisualizer::TickPlacement));
 return true;
}
bool FLxPolylineRoadVisualizer::VisProxyHandleClick(FEditorViewportClient* Client,HComponentVisProxy* Proxy,const FViewportClick& Click)
{
 if(!Proxy || !Proxy->IsA(HLxPolylinePointProxy::StaticGetType())) return false;
 const auto* P=static_cast<HLxPolylinePointProxy*>(Proxy);
 if(!SelectPoint(P->Component.Get(),P->Index)) return false;
 if(Client) { Client->SetWidgetMode(UE::Widget::WM_Translate);Client->Invalidate(); }return true;
}
bool FLxPolylineRoadVisualizer::HandleModifiedClick(FEditorViewportClient* Client,HHitProxy* Proxy,const FViewportClick& Click)
{
 auto* Road=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor());
 if(!Road || !Click.IsShiftDown() || Click.IsControlDown() || Click.IsAltDown() || Click.GetKey()!=EKeys::LeftMouseButton) return false;
 if(Road->PointCount>=128 || Road->PointsMeters.IsEmpty()) return true;
 FHitResult Hit;
 const FVector Start=Click.GetOrigin();
 if(!Road->GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+Click.GetDirection()*HALF_WORLD_MAX,
  ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(RoadPlacePoint),true,Road))) return true;
 FVector Point=Hit.ImpactPoint;
 if(Road->bFollowTerrain)
  Point.Z=Road->GetActorTransform().TransformPosition(Road->PointsMeters.Last()*100.).Z;
 const FVector Local=Road->GetActorTransform().InverseTransformPosition(Point)/100.;
 if(FVector::Dist2D(Road->PointsMeters.Last(),Local)<.01) return true;
 if(Road->bFollowTerrain)
 {
  {
   const FScopedTransaction Scope(NSLOCTEXT("CoastalRoad","PlacePoint","连续铺设道路"));
   if(GUndo) GUndo->StoreUndo(Road,Road->CaptureTerrainHandleChange(Road->PointCount-1));
   PointIndex=Road->PointsMeters.Add(Local);
   Road->PointCount=Road->PointsMeters.Num();
   Road->NormalizeParameters();
   Road->MarkPackageDirty();
  }
  Road->MarkGeometryDirty();
  bPlacementDirty=true;
  HoverMeters.Reset();
  Road->UpdateLiveRoad(nullptr,PointIndex);
  Client->Invalidate();
  return true;
 }
 const FScopedTransaction Scope(NSLOCTEXT("CoastalRoad","PlacePoint","连续铺设道路"));
 Road->Modify();
 FProperty* Property=FindFProperty<FProperty>(Road->GetClass(),GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,PointsMeters));
 Road->PreEditChange(Property);
 PointIndex=Road->PointsMeters.Add(Local);
 Road->PointCount=Road->PointsMeters.Num();
 FPropertyChangedEvent Event(Property,EPropertyChangeType::ValueSet);
 Road->PostEditChangeProperty(Event);
 Client->Invalidate();
 return true;
}
UActorComponent* FLxPolylineRoadVisualizer::GetEditedComponent() const { return Edited.GetComponent(); }
bool FLxPolylineRoadVisualizer::GetWidgetLocation(const FEditorViewportClient* Client,FVector& Location) const
{
 const auto* A=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor());if(!A || !A->PointsMeters.IsValidIndex(PointIndex)) return false;
 Location=A->GetRoadHandleLocation(PointIndex);return true;
}
void FLxPolylineRoadVisualizer::TrackingStarted(FEditorViewportClient* Client)
{
 if(auto* A=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor());A && A->PointsMeters.IsValidIndex(PointIndex) && !Transaction && !TerrainChange)
 {
  if(A->bFollowTerrain)
  {
   InitialPosition=A->PointsMeters[PointIndex];
   Accumulated=InitialPosition*100.;
   TerrainChange=A->CaptureTerrainHandleChange(PointIndex);
   return;
  }
  Transaction=MakeUnique<FScopedTransaction>(NSLOCTEXT("LxPolylineRoad","MovePoint","移动道路控制点"));A->Modify();Accumulated=A->PointsMeters[PointIndex]*100.; }
}
bool FLxPolylineRoadVisualizer::HandleInputDelta(FEditorViewportClient* Client,FViewport* Viewport,FVector& Translation,FRotator& Rotation,FVector& Scale)
{
 auto* A=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor());if(!A || !A->PointsMeters.IsValidIndex(PointIndex)) return false;
 if(Translation.ContainsNaN() || Translation.IsNearlyZero()) return true;
 TrackingStarted(Client);Accumulated+=A->GetActorTransform().InverseTransformVector(Translation);
 if(A->bFollowTerrain)
 {
  if(!bTerrainDragPending)
  {
   bRestoreDragCollision=A->GetActorEnableCollision();
   if(bRestoreDragCollision) A->SetActorEnableCollision(false);
   bTerrainDragPending=true;
  }
  A->MoveTerrainHandle(PointIndex,Accumulated/100.);
  A->UpdateLiveRoad(nullptr,PointIndex);
  if(Client) Client->Invalidate(false,false);
  return true;
 }
 FProperty* Property=FindFProperty<FProperty>(A->GetClass(),GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,PointsMeters));
 A->PreEditChange(Property);A->PointsMeters[PointIndex]=Accumulated/100.;
 FPropertyChangedEvent Event(Property,EPropertyChangeType::Interactive);A->PostEditChangeProperty(Event);return true;
}
void FLxPolylineRoadVisualizer::TrackingStopped(FEditorViewportClient* Client,bool bMoved)
{
 if(TerrainChange)
 {
  if(auto* Road=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor()))
  {
   Road->EndLiveRoad();
   if(bRestoreDragCollision) Road->SetActorEnableCollision(true);
   if(bTerrainDragPending && Road->PointsMeters.IsValidIndex(PointIndex) && Road->PointsMeters[PointIndex]!=InitialPosition)
   {
    {
     const FScopedTransaction Scope(NSLOCTEXT("LxPolylineRoad","MovePoint","移动道路控制点"));
     if(GUndo) GUndo->StoreUndo(Road,MoveTemp(TerrainChange));
     Road->MarkPackageDirty();
    }
    Road->CommitTerrainHandle();
   }
  }
 }
 else if(bMoved) if(auto* A=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor())) A->RerunConstructionScripts();
 TerrainChange.Reset();
 bRestoreDragCollision=false;
 bTerrainDragPending=false;
 Transaction.Reset();
}
FLxPolylineRoadVisualizer::~FLxPolylineRoadVisualizer()
{
 FTSTicker::GetCoreTicker().RemoveTicker(PlacementTicker);
}
void FLxPolylineRoadVisualizer::FinishPlacement()
{
 auto* Road=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor());
 if(Road && bPlacementDirty) Road->CommitTerrainHandle();
 else if(Road && HoverMeters.IsSet()) Road->EndLiveRoad();
 bPlacementDirty=false;
 HoverMeters.Reset();
}
bool FLxPolylineRoadVisualizer::TickPlacement(float)
{
 auto* Road=Cast<ALxPolylineRoadActor>(Edited.GetParentOwningActor());
 if(!Road || !GEditor) return false;
 if(bTerrainDragPending || TerrainChange) return true;
 auto* Viewport=GEditor->GetActiveViewport();
 FEditorViewportClient* Client=nullptr;
 for(auto* Candidate:GEditor->GetAllViewportClients())
  if(Viewport && Candidate && Candidate->Viewport==Viewport) {Client=Candidate;break;}
 if(!Client || !Client->IsShiftPressed() || Client->IsAltPressed() || Client->IsCtrlPressed())
 {
  FinishPlacement();
  return true;
 }
 if(Road->PointCount>=128 || Road->PointsMeters.IsEmpty()) return true;
 const FViewportCursorLocation Cursor=Client->GetCursorWorldLocationFromMousePos();
 FHitResult Hit;
 const FVector Start=Cursor.GetOrigin();
 if(!Road->GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+Cursor.GetDirection()*HALF_WORLD_MAX,ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(RoadPlacementHover),true,Road)))
 {
  if(HoverMeters.IsSet()) {HoverMeters.Reset();if(bPlacementDirty) Road->UpdateLiveRoad();else Road->EndLiveRoad();Client->Invalidate(false,false);}
  return true;
 }
 FVector Point=Hit.ImpactPoint;
 Point.Z=Road->GetActorTransform().TransformPosition(Road->PointsMeters.Last()*100.).Z;
 const FVector Local=Road->GetActorTransform().InverseTransformPosition(Point)/100.;
 if(HoverMeters.IsSet() && HoverMeters->Equals(Local,.01)) return true;
 HoverMeters=Local;
 Road->UpdateLiveRoad(&Local);
 Client->Invalidate(false,false);
 return true;
}
void FLxPolylineRoadVisualizer::EndEditing()
{
 FTSTicker::GetCoreTicker().RemoveTicker(PlacementTicker);
 TrackingStopped(nullptr,false);
 FinishPlacement();
 Edited.Reset();
 PointIndex=INDEX_NONE;
}
