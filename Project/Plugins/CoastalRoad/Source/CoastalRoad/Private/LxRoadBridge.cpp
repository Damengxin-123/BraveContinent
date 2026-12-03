#include "LxRoadBridge.h"
#include "LxPolylineRoadActor.h"
#include "WaterBodyRiverComponent.h"
#include "WaterSplineComponent.h"

namespace LxRoadBridge
{
 /** 与地面查询约定一致，空白区域只允许出现在两个有效桥台之间。 */
 constexpr double Missing=TNumericLimits<double>::Lowest();
 /** 一处横断面的地面、两端岸地和水域证据，均为本轮求解数据。 */
 struct FSection
 {
  /** 中心、两条路缘、两条步道外缘的地面高度。 */
  double Ground[5];
  /** 每条采样线从起点至此的最高岸地。 */
  double Before[5];
  /** 五条采样线共同形成的最小凹陷深度。 */
  double Relief=0.;
  /** 沿道路的水平累计距离。 */
  double Station=0.;
  /** 中心线实际进入的河流。 */
  const UWaterBodyRiverComponent* River=nullptr;
  /** 当地河面标高，供桥下净空校验。 */
  double WaterZ=Missing;
  /** 桥台必须在已加载的全幅岸地上落脚。 */
  bool IsBank() const
  {
   for(double Z:Ground) if(Z==Missing) return false;
   return River==nullptr;
  }
 };

 /** 就近取河流横断面；查询高度回到河面，避免高架道路离水面过远导致误选河段。 */
 double RiverSide(const UWaterBodyRiverComponent& River,const FVector& P,double& Surface,bool& Inside)
 {
  const UWaterSplineComponent* Spline=River.GetWaterSpline();
  Inside=false;
  if(!Spline || Spline->GetNumberOfSplinePoints()<2) return 0.;
  constexpr auto World=ESplineCoordinateSpace::World;
  float Key=Spline->FindInputKeyClosestToWorldLocation(P);
  FVector Axis=Spline->GetLocationAtSplineInputKey(Key,World);
  Key=Spline->FindInputKeyClosestToWorldLocation(FVector(P.X,P.Y,Axis.Z));
  Axis=Spline->GetLocationAtSplineInputKey(Key,World);
  const FVector Dir=Spline->GetDirectionAtSplineInputKey(Key,World).GetSafeNormal2D();
  const FVector Delta=P-Axis;
  const double Side=Dir.X*Delta.Y-Dir.Y*Delta.X;
  const double Along=Dir.X*Delta.X+Dir.Y*Delta.Y;
  Surface=Axis.Z;
  const bool bBeyondEnd=(Key<=KINDA_SMALL_NUMBER && Along<0.) ||
   (Key>=Spline->GetNumberOfSplinePoints()-1-KINDA_SMALL_NUMBER && Along>0.);
  Inside=!bBeyondEnd && !Dir.IsNearlyZero() && FMath::Abs(Side)<River.GetRiverWidthAtSplineInputKey(Key)*.5 &&
   !River.IsWorldLocationInExclusionVolume(FVector(P.X,P.Y,Surface));
  return Side;
 }

 /** 进入、离开同一河道时须位于异侧，拒绝顺河走或同岸短暂擦过水面。 */
 bool CrossesRiver(const TArray<FSection>& Sections,const TArray<FVector>& Path,int32 First,int32 Last)
 {
  for(int32 I=First+1;I<Last;++I)
  {
   const auto* River=Sections[I].River;
   if(!River) continue;
   int32 End=I;
   while(End+1<Last && Sections[End+1].River==River) ++End;
   double Surface=0.;bool Inside=false;
   const double StartSide=RiverSide(*River,Path[I-1],Surface,Inside);
   const double EndSide=RiverSide(*River,Path[End+1],Surface,Inside);
   if(StartSide*EndSide<0.) return true;
   I=End;
  }
  return false;
 }

 /** 按两岸和手动纵坡分段试算桥面；净空不足时整跨保持原道路。 */
 bool FitDeck(const ALxPolylineRoadActor& Road,const TArray<FSection>& Sections,const TArray<bool>& Designed,
  int32 First,int32 Last,bool bRiver,TArray<FVector>& Path)
 {
  TArray<double> Heights;
  Heights.Add(Path[First].Z);
  double Deepest=0.;
  bool bOpenAcrossRiver=false;
  int32 Anchor=First;
  for(int32 Next=First+1;Next<=Last;++Next)
  {
   if(Next!=Last && !Designed[Next]) continue;
   const double Length=Sections[Next].Station-Sections[Anchor].Station;
   for(int32 I=Anchor+1;I<=Next;++I)
   {
    const double T=(Sections[I].Station-Sections[Anchor].Station)/FMath::Max(Length,.01);
    const double Z=FMath::Lerp(Path[Anchor].Z,Path[Next].Z,T);
    Heights.Add(Z);
    if(I==Last) continue;
    const FSection& S=Sections[I];
    double Highest=Missing;
    for(double H:S.Ground) Highest=FMath::Max(Highest,H);
    const double Clearance=Highest==Missing ? TNumericLimits<double>::Max() : Z-Highest;
    if(Clearance<-.5 || (S.River && Z-Road.RoadDepth*100.<=S.WaterZ)) return false;
    if(S.River && Clearance>Road.RoadDepth*100.) bOpenAcrossRiver=true;
    Deepest=FMath::Max(Deepest,FMath::Min(Clearance,S.Relief));
   }
   Anchor=Next;
  }
  if(!(bRiver && bOpenAcrossRiver) && Deepest<Road.BridgeMinDepth*100.) return false;
  for(int32 I=First+1;I<Last;++I) Path[I].Z=Heights[I-First];
  return true;
 }

 TArray<FIntPoint> FindSpans(const ALxPolylineRoadActor& Road,TArray<FVector>& Path,
  const TArray<bool>& Designed,const TArray<UWaterBodyRiverComponent*>& Rivers,
  TFunctionRef<double(const FVector2D&)> GroundAt)
 {
  TArray<FIntPoint> Spans;
  if(Path.Num()<3) return Spans;
  const double Edge=Road.RoadWidth*50.+(Road.bGenerateCurb ? Road.CurbWidth*100. : 0.);
  const double Offsets[]={0.,-Edge,Edge,-Edge-Road.Sidewalk.WidthCm(false),Edge+Road.Sidewalk.WidthCm(true)};
  TArray<FSection> Sections;
  Sections.SetNum(Path.Num());
  double Before[]={Missing,Missing,Missing,Missing,Missing};
  for(int32 I=0;I<Path.Num();++I)
  {
   FSection& S=Sections[I];
   const FVector P=Path[I],Prev=Path[FMath::Max(0,I-1)],Next=Path[FMath::Min(I+1,Path.Num()-1)];
   const FVector Dir=((P-Prev).GetSafeNormal2D()+(Next-P).GetSafeNormal2D()).GetSafeNormal2D();
   const FVector Right(-Dir.Y,Dir.X,0.);
   if(I>0) S.Station=Sections[I-1].Station+FVector::Dist2D(P,Prev);
   for(int32 K=0;K<5;++K)
   {
    S.Ground[K]=GroundAt(FVector2D(P+Right*Offsets[K]));
    S.Before[K]=Before[K]=FMath::Max(Before[K],S.Ground[K]);
   }
   for(const auto* River:Rivers)
   {
    double Z=0.;bool Inside=false;
    RiverSide(*River,P,Z,Inside);
    if(Inside && S.Ground[0]<=Z+.5 && Z>S.WaterZ) { S.River=River;S.WaterZ=Z; }
   }
  }
  double After[]={Missing,Missing,Missing,Missing,Missing};
  for(int32 I=Sections.Num()-1;I>=0;--I)
  {
   FSection& S=Sections[I];
   S.Relief=TNumericLimits<double>::Max();
   for(int32 K=0;K<5;++K)
   {
    After[K]=FMath::Max(After[K],S.Ground[K]);
    const double Bank=FMath::Min(S.Before[K],After[K]);
    const double Drop=Bank==Missing ? 0. : (S.Ground[K]==Missing ? TNumericLimits<double>::Max() : Bank-S.Ground[K]);
    S.Relief=FMath::Min(S.Relief,Drop);
   }
  }
  const double Shoulder=FMath::Min(25.,Road.BridgeMinDepth*25.);
  int32 First=INDEX_NONE;
  for(int32 I=0;I<Sections.Num();++I)
  {
   if(Sections[I].Relief>Shoulder || Sections[I].River)
   {
    if(First==INDEX_NONE && I>0 && Sections[I-1].Relief<=Shoulder && Sections[I-1].IsBank()) First=I-1;
    continue;
   }
   if(First!=INDEX_NONE && Sections[I].IsBank() &&
    Sections[I].Station-Sections[First].Station>=Road.BridgeMinLength*100. &&
    FitDeck(Road,Sections,Designed,First,I,CrossesRiver(Sections,Path,First,I),Path))
    Spans.Emplace(First,I);
   First=INDEX_NONE;
  }
  return Spans;
 }
}
