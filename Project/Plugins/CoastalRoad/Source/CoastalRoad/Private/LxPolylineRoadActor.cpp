#include "LxPolylineRoadActor.h"
#include "LxAssembly/GeneratedMesh/LxCompactProceduralMeshComponent.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshRenderComponent.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshBuild.h"
#include "Curve/PolygonOffsetUtils.h"
#include "Curve/PolygonIntersectionUtils.h"
#include "ConstrainedDelaunay2.h"
#include "Arrangement2d.h"
#include "Spatial/SegmentTree3.h"
#include "Spatial/PointHashGrid2.h"
#include "EngineUtils.h"
#include "Misc/Change.h"
#include "LandscapeProxy.h"
#include "LxRoadBridge.h"
#include "WaterBodyRiverActor.h"
#include "WaterBodyRiverComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"
#include "Serialization/MemoryWriter.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UnrealType.h"

namespace LxPolylineRoad
{
 using namespace UE::Geometry;
 /** 一条道路的世界中心线和布尔输入，临时求解数据不写入资产。 */
 struct FSource
 {
  /** 所属道路。 */
  ALxPolylineRoadActor* Actor=nullptr;
  /** 含平滑过渡及连接延伸的中心线。 */
  TArray<FVector> Path;
  /** 成对的桥台中心线采样下标，标记桥下留空的区间。 */
  TArray<FIntPoint> BridgeSpans;
  /** 路面覆盖区域。 */
  TArray<FGeneralPolygon2d> Surface;
  /** 含外扩路缘石的区域。 */
  TArray<FGeneralPolygon2d> Expanded;
  /** 由真实路网边界分配给本道路的人行道覆盖。 */
  TArray<FGeneralPolygon2d> Walk;
  /** 每十六段的平面包围盒，用于精确最近段查询，等距时仍保留原段顺序。 */
  TArray<FBox2D> SegmentBlocks;
  /** 对完成标高计算的固定中心线建立粗筛索引。 */
  void IndexPath()
  {
   SegmentBlocks.Reset();
   for(int32 I=1;I<Path.Num();++I)
   {
    if((I-1)%16==0) { SegmentBlocks.Emplace(ForceInit); SegmentBlocks.Last()+=FVector2D(Path[I-1]); }
    SegmentBlocks.Last()+=FVector2D(Path[I]);
   }
  }
  /** 初始路径范围，用于邻接粗筛。 */
  FBox Bounds=FBox(ForceInit);
 };
 /** 对外轮廓和洞边建立平面索引，供沿边铺石及侧壁查询复用。 */
 struct FOutlineIndex
 {
  /** 保存有向轮廓边的空间树。 */
  FSegmentTree3 Tree;
  /** 空边界不参与查询。 */
  bool bValid=false;
  /** 将各环按绕序投影到同一平面。 */
  explicit FOutlineIndex(const TArray<FGeneralPolygon2d>& Polygons)
  {
   TArray<FSegment3d> Edges;
   const auto AddLoop=[&](const FPolygon2d& Loop)
   {
    for(int32 I=0;I<Loop.VertexCount();++I)
    {
     const FVector A(Loop[I],0.),B(Loop[(I+1)%Loop.VertexCount()],0.);
     if(A!=B) Edges.Emplace(A,B);
    }
   };
   for(const FGeneralPolygon2d& Poly:Polygons)
   {
    AddLoop(Poly.GetOuter());
    for(const auto& Hole:Poly.GetHoles()) AddLoop(Hole);
   }
   bValid=!Edges.IsEmpty();
   if(bValid) Tree.Build(Edges);
  }
  /** 从查询位置找到最近的有向边。 */
  bool Nearest(FVector2d XY,FSegmentTree3::FSegment& Out) const
  { return bValid && Tree.FindNearestSegment(FVector(XY,0.),Out); }
 };
 /** 一套材质的显式硬边网格。 */
 struct FMesh
 {
  /** 局部顶点。 */
  TArray<FVector> V;
  /** 三角形索引。 */
  TArray<int32> I;
  /** 顶点法线。 */
  TArray<FVector> N;
  /** 米制纹理坐标。 */
  TArray<FVector2D> UV;
  /** 顶点切线。 */
  TArray<FProcMeshTangent> T;
  /** 路口合并后的边界，为路缘石提供铺设方向。 */
  const FOutlineIndex* CurbOutline=nullptr;
  /** 以实际米制投影铺板，路缘石沿边界裁成等长或缩短的小段。 */
  void StoneUVs(const FVector& A,const FVector& B,const FVector& C,FVector2D (&Coords)[3]) const
  {
   const FVector Points[]={A,B,C};
   const FVector Center=(A+B+C)/3.;
   const FVector Face=FVector::CrossProduct(B-A,C-A).GetSafeNormal().GetAbs();
   if(CurbOutline)
   {
    const FVector2d Mid(Center.X,Center.Y);
    FVector2d Start(0,0),Axis(1,0);
    double StoneLength=115.;
    FSegmentTree3::FSegment Edge;
    if(CurbOutline->Nearest(Mid,Edge) && Edge.Segment.Extent>=.005)
    {
     Start=FVector2d(Edge.Segment.StartPoint());
     Axis=FVector2d(Edge.Segment.Direction);
     const double Length=2.*Edge.Segment.Extent;
     StoneLength=Length/FMath::Max(1,FMath::CeilToInt(Length/115.));
    }
    for(int K=0;K<3;++K)
    {
     const FVector2d Offset=FVector2d(Points[K].X,Points[K].Y)-Start;
     Coords[K]=FVector2D(Offset.Dot(Axis)/StoneLength/4.,(Face.Z>.5?(Axis.X*Offset.Y-Axis.Y*Offset.X):Points[K].Z)/400.);
    }
    return;
   }
   for(int K=0;K<3;++K)
   {
    const FVector& P=Points[K];
    Coords[K]=(Face.Z>=Face.X && Face.Z>=Face.Y)?FVector2D(P.X,P.Y)/400.:
     (Face.X>Face.Y?FVector2D(P.Y,P.Z):FVector2D(P.X,P.Z))/400.;
   }
  }
  /** 添加朝向指定法线的三角形，自动纠正引擎绕序。 */
  void Triangle(FVector A,FVector B,FVector C,FVector Normal,const FTransform& Transform)
  {
   if(FVector::CrossProduct(C-A,B-A).SizeSquared()<1.e-10) return;
   if(FVector::DotProduct(FVector::CrossProduct(C-A,B-A),Normal)<0) Swap(B,C);
   const FVector NA=Transform.InverseTransformPosition(A),NB=Transform.InverseTransformPosition(B),NC=Transform.InverseTransformPosition(C);
   const FVector LocalNormal=FVector::CrossProduct(NC-NA,NB-NA).GetSafeNormal();
   FVector2D Coords[3];StoneUVs(A,B,C,Coords);
   const FVector2D DU=Coords[1]-Coords[0],DV=Coords[2]-Coords[0];
   const double Det=DU.X*DV.Y-DU.Y*DV.X;
   FVector Tangent=FMath::Abs(Det)>UE_SMALL_NUMBER?((NB-NA)*DV.Y-(NC-NA)*DU.Y)/Det:NB-NA;
   Tangent=(Tangent-LocalNormal*FVector::DotProduct(Tangent,LocalNormal)).GetSafeNormal();
   const FVector Bitangent=FMath::Abs(Det)>UE_SMALL_NUMBER?((NC-NA)*DU.X-(NB-NA)*DV.X)/Det:NC-NA;
   const bool bFlip=FVector::DotProduct(FVector::CrossProduct(LocalNormal,Tangent),Bitangent)<0;
   const int32 Base=V.Num();V.Append({NA,NB,NC});I.Append({Base,Base+1,Base+2});
   for(const FVector2D& Coord:Coords) { UV.Add(Coord);N.Add(LocalNormal);T.Emplace(Tangent,bFlip); }
  }
  /** 提交单个材质分区；碰撞由正式构建单独提交。 */
  void Submit(UProceduralMeshComponent* Mesh,int32 Slot,UMaterialInterface* Material)
  {
   FProcMeshSection Section;Section.ProcVertexBuffer.SetNum(V.Num());
   for(int32 Index=0;Index<V.Num();++Index)
   {
    FProcMeshVertex& Vertex=Section.ProcVertexBuffer[Index];
    Vertex.Position=V[Index];Vertex.Normal=N[Index];Vertex.UV0=UV[Index];Vertex.Tangent=T[Index];Vertex.Color=FColor::White;
    Section.SectionLocalBox+=Vertex.Position;
   }
   for(int32 Index:I) Section.ProcIndexBuffer.Add(uint32(Index));
   CastChecked<ULxCompactProceduralMeshComponent>(Mesh)->SetVisualMeshSection(Slot,MoveTemp(Section));
   Mesh->SetMaterial(Slot,Material);
  }
 };
 /** 输入米制值量化到两位小数并约束有限范围。 */
 float Meters(float Value,float Minimum,float Maximum=10000.f)
 { return FMath::IsFinite(Value)?FMath::RoundToFloat(FMath::Clamp(Value,Minimum,Maximum)*100.f)/100.f:Minimum; }
 /** 生成硬折线或与原始两侧线段相切的圆滑路径，限制相邻过渡互相侵占。 */
 TArray<FVector> Sample(const ALxPolylineRoadActor& Actor,TArray<FIntPoint>& Knots)
 {
  TArray<FVector> Controls,Result;
  for(int32 Index=0;Index<Actor.PointsMeters.Num();++Index)
  {
   const FVector Local=Actor.PointsMeters[Index]*100.;
   FVector P=Actor.GetActorTransform().TransformPosition(Local);
   // 贴地与标高在后续分别求解，控制点的抬升不能改变圆角半径或渗入相邻贴地段。
   if(Actor.bFollowTerrain) P.Z=Actor.GetActorTransform().TransformPosition(FVector(Local.X,Local.Y,0.)).Z;
   if(!Controls.IsEmpty() && FVector::DistSquared2D(P,Controls.Last())<=.01) continue;
   Controls.Add(P);
   // X 为原始控制点下标，Y 为该点在圆滑后路径上的采样下标。
   Knots.Emplace(Index,0);
  }
  if(Controls.Num()<2) return Result;
  Result.Add(Controls[0]);
  for(int32 I=1;I+1<Controls.Num();++I)
  {
   const FVector P=Controls[I];
   const double L=Actor.bFollowTerrain ? FVector::Dist2D(P,Controls[I-1]) : FVector::Distance(P,Controls[I-1]);
   const double R=Actor.bFollowTerrain ? FVector::Dist2D(P,Controls[I+1]) : FVector::Distance(P,Controls[I+1]);
   const double Cut=FMath::Min3(double(Actor.CornerSmoothing)*100.,L*.49,R*.49);
   if(Cut<.01) { Knots[I].Y=Result.Add(P);continue; }
   const FVector A=P+(Controls[I-1]-P)*(Cut/L),B=P+(Controls[I+1]-P)*(Cut/R);
   int32 Steps=FMath::Clamp(FMath::CeilToInt(Cut/40.),4,32);
   if(Actor.bFollowTerrain) Steps+=Steps%2;
   Knots[I].Y=Result.Num()+Steps/2;
   Result.Add(A);
   for(int32 K=1;K<=Steps;++K)
   { const double T=double(K)/Steps;Result.Add(A*FMath::Square(1-T)+P*(2*T*(1-T))+B*(T*T)); }
  }
  Knots.Last().Y=Result.Add(Controls.Last());return Result;
 }
 /** 一轮路网求解共享的地面查询。只接受地形及显式标记的静态网格，避开道路自身和建筑。 */
 struct FGround
 {
  /** 用未命中的标记保存空结果，地形边界外沿用道路自己的标高。 */
  static constexpr double Missing = TNumericLimits<double>::Lowest();
  /** 本轮接收查询的世界。 */
  UWorld* World;
  /** 延迟收集地形，普通道路无需遍历场景。 */
  bool bReady=false;
  /** 已加载的原生地形。 */
  TArray<ALandscapeProxy*> Landscapes;
  /** 带道路地面标签并启用查询碰撞的网格。 */
  TArray<UStaticMeshComponent*> GroundMeshes;
  /** 已加载的原生河流组件，供所有候选道路共用。 */
  TArray<UWaterBodyRiverComponent*> Rivers;
  /** 同一世界坐标在本轮内只查询一次。 */
  TMap<FVector2D,double> Cache;

  /** 绑定本轮几何所在世界。 */
  explicit FGround(UWorld* InWorld):World(InWorld) {}
  /** 返回指定平面坐标的最高地面，内部单位为厘米。 */
  double At(const FVector2D& XY)
  {
   if(const double* Known=Cache.Find(XY)) return *Known;
   if(!bReady)
   {
    bReady=true;
    for(TActorIterator<ALandscapeProxy> It(World);It;++It)
     if(It->ComponentSizeQuads>0) Landscapes.Add(*It);
    for(TActorIterator<AWaterBodyRiver> It(World);It;++It)
     if(auto* River=Cast<UWaterBodyRiverComponent>(It->GetWaterBodyComponent())) Rivers.Add(River);
    for(TActorIterator<AStaticMeshActor> It(World);It;++It)
     if(It->ActorHasTag(TEXT("道路地面")) && It->GetStaticMeshComponent()->IsQueryCollisionEnabled())
      GroundMeshes.Add(It->GetStaticMeshComponent());
   }
   double Z=Missing;
   for(const ALandscapeProxy* Land:Landscapes)
   {
    const auto H=Land->GetHeightAtLocation(FVector(XY,Land->GetActorLocation().Z));
    if(H.IsSet()) Z=FMath::Max(Z,double(H.GetValue()));
   }
   for(UStaticMeshComponent* Mesh:GroundMeshes)
   {
    const FBox Bounds=Mesh->Bounds.GetBox();
    if(!Bounds.IsInsideOrOnXY(FVector(XY,0.))) continue;
    FHitResult Hit;
    if(Mesh->LineTraceComponent(Hit,FVector(XY,Bounds.Max.Z+10.),FVector(XY,Bounds.Min.Z-10.),FCollisionQueryParams(SCENE_QUERY_STAT(RoadTerrain),true)))
     Z=FMath::Max(Z,Hit.ImpactPoint.Z);
   }
   Cache.Add(XY,Z);
   return Z;
  }

  /** 检查已提交分区依赖的每个地面高度，包括后来出现或移除的地面。 */
  bool Unchanged(const TMap<FVector2D,double>& Previous)
  {
   for(const auto& Sample:Previous)
    if(At(Sample.Key)!=Sample.Value) return false;
   return true;
  }
 };

 /** 横断面取中心、路缘和步道外缘的最高点，路面保持横向平整。 */
 double SectionGround(const ALxPolylineRoadActor& Actor,const FVector& P,const FVector& Direction,FGround& Ground)
 {
  const FVector Right=FVector(-Direction.Y,Direction.X,0.).GetSafeNormal();
  const double HalfWidth=Actor.RoadWidth*50.+(Actor.bGenerateCurb ? Actor.CurbWidth*100. : 0.);
  double Terrain=FGround::Missing;
  for(double Offset:{0.,-HalfWidth,HalfWidth,-HalfWidth-Actor.Sidewalk.WidthCm(false),HalfWidth+Actor.Sidewalk.WidthCm(true)})
   Terrain=FMath::Max(Terrain,Ground.At(FVector2D(P+Offset*Right)));
  return Terrain;
 }

 /** 沿水平里程平顺自然纵断面，保留两端标高，限制密集地形峰谷引入的反复变坡。 */
 void SmoothGroundProfile(TArray<FVector>& Path,int32 First,int32 Last,double Radius)
 {
  if(Last<=First+1 || !(Radius>0.)) return;
  const int32 Count=Last-First+1;
  TArray<double> Station,Height,Upper;
  Station.SetNumUninitialized(Count);Height.SetNumUninitialized(Count);Upper.SetNumZeroed(Count);
  Station[0]=0.;Height[0]=Path[First].Z;
  for(int32 I=1;I<Count;++I)
  {
   Station[I]=Station[I-1]+FVector::Dist2D(Path[First+I],Path[First+I-1]);
   Height[I]=Path[First+I].Z;
  }
  const double Length=Station.Last();
  if(Length<UE_SMALL_NUMBER) return;
  // 非等距采样上的隐式扩散，两轮共用固定端点。直坡的二阶差分为零，坡度保持不变。
  const double Scale=FMath::Square(FMath::Min(Radius,Length)*.5);
  for(int32 Pass=0;Pass<2;++Pass)
  {
   for(int32 I=1;I<Count-1;++I)
   {
    const double Left=FMath::Max(.001,Station[I]-Station[I-1]);
    const double Right=FMath::Max(.001,Station[I+1]-Station[I]);
    const double A=2.*Scale/(Left*(Left+Right)),B=2.*Scale/(Right*(Left+Right));
    const double Denom=1.+A+B+A*Upper[I-1];
    Upper[I]=-B/Denom;
    Height[I]=(Height[I]+A*Height[I-1])/Denom;
   }
   for(int32 I=Count-2;I>0;--I) Height[I]-=Upper[I]*Height[I+1];
  }
  // 用稀疏变坡点控制最终路面。各区间共享切线，单调三次插值不会在坡顶、坡底过冲。
  const int32 Segments=FMath::Clamp(FMath::CeilToInt(Length/FMath::Max(.001,2.*Radius)),1,Count-1);
  const double Spacing=Length/Segments;
  TArray<double> Grade,Tangent;
  Grade.SetNumUninitialized(Segments+1);Tangent.SetNumUninitialized(Segments+1);
  Grade[0]=Height[0];Grade.Last()=Height.Last();
  int32 Sample=0;
  for(int32 I=1;I<Segments;++I)
  {
   const double At=I*Spacing;
   while(Sample+2<Count && Station[Sample+1]<At) ++Sample;
   const double Alpha=(At-Station[Sample])/FMath::Max(UE_SMALL_NUMBER,Station[Sample+1]-Station[Sample]);
   Grade[I]=FMath::Lerp(Height[Sample],Height[Sample+1],Alpha);
  }
  Tangent[0]=Grade[1]-Grade[0];Tangent.Last()=Grade.Last()-Grade[Segments-1];
  for(int32 I=1;I<Segments;++I)
  {
   const double A=Grade[I]-Grade[I-1],B=Grade[I+1]-Grade[I];
   Tangent[I]=A*B>0. ? 2.*A*B/(A+B) : 0.;
  }
  for(int32 I=1;I<Count-1;++I)
  {
   const double Position=Station[I]/Spacing;
   const int32 K=FMath::Min(FMath::FloorToInt(Position),Segments-1);
   Path[First+I].Z=FMath::CubicInterp(Grade[K],Tangent[K],Grade[K+1],Tangent[K+1],Position-K);
  }
 }

 /** 根据相邻控制点坡度生成单调切线，在坡顶和坡底平顺换向并避免越过设计标高。 */
 TArray<double> GradeTangents(const TArray<FIntPoint>& Knots,const TArray<double>& Stations,const TArray<FVector>& Handles)
 {
  TArray<double> Slopes;
  for(int32 I=1;I<Knots.Num();++I)
  {
   const FIntPoint A=Knots[I-1],B=Knots[I];
   Slopes.Add((Handles[B.X].Z-Handles[A.X].Z)/FMath::Max(.01,Stations[B.Y]-Stations[A.Y]));
  }
  TArray<double> Tangents;
  Tangents.Add(Slopes[0]);
  for(int32 I=1;I<Slopes.Num();++I)
  {
   const double A=Slopes[I-1],B=Slopes[I];
   Tangents.Add(A*B>0. ? 2.*A*B/(A+B) : 0.);
  }
  Tangents.Add(Slopes.Last());
  return Tangents;
 }
 /** 最近中心线位置，保留线性插值高度。 */
 FVector Closest(const FSource& Source,FVector2d P,double& Distance,FVector* OutDirection=nullptr)
 {
  const auto& Path=Source.Path;
  FVector Result=Path[0]; Distance=TNumericLimits<double>::Max();
  int32 BestSegment=MAX_int32,FirstBlock=0;
  double BestBox=TNumericLimits<double>::Max();
  for(int32 B=0;B<Source.SegmentBlocks.Num();++B)
  {
   const double D=Source.SegmentBlocks[B].ComputeSquaredDistanceToPoint(P);
   if(D<BestBox) { BestBox=D;FirstBlock=B; }
  }
  // 先取得紧的距离上界，再检查所有可能更近的块；交叉或等距线段沿用原始优先顺序。
  const auto Visit=[&](int32 B)
  {
   const int32 End=FMath::Min(Path.Num(),B*16+17);
   for(int32 I=B*16+1;I<End;++I)
   {
    const FVector A=Path[I-1],D=Path[I]-A;
    const double T=FMath::Clamp(((P.X-A.X)*D.X+(P.Y-A.Y)*D.Y)/FMath::Max(.0001,D.SizeSquared2D()),0.,1.);
    const FVector Q=A+D*T;const double DS=FMath::Square(P.X-Q.X)+FMath::Square(P.Y-Q.Y);
    if(DS<Distance || (DS==Distance && I<BestSegment))
    { Distance=DS;BestSegment=I;Result=Q;if(OutDirection) *OutDirection=D; }
   }
  };
  Visit(FirstBlock);
  for(int32 B=0;B<Source.SegmentBlocks.Num();++B)
   if(B!=FirstBlock && Source.SegmentBlocks[B].ComputeSquaredDistanceToPoint(P)<=Distance) Visit(B);
  Distance=FMath::Sqrt(Distance);return Result;
 }
 /** 使用引擎 Clipper 并集偏移，尖角采用有限斜接以防极端回折产生长刺。 */
 bool Footprint(const TArray<FVector>& Path,double Width,TArray<FGeneralPolygon2d>& Result)
 {
  TArray<FVector2d> XY;for(const FVector P:Path) XY.Emplace(P.X,P.Y);
  FOffsetPolygon2d Offset;Offset.Polygons.Add(MakeArrayView(XY));
  // UE5.8 内置 Clipper 的开放路径偏移参数表示总宽度，内部会除以二。
  Offset.Offset=Width*2.;
  Offset.JoinType=EPolygonOffsetJoinType::Miter;Offset.MiterLimit=4.;Offset.EndType=EPolygonOffsetEndType::Butt;
  if(!Offset.ComputeResult()) return false;
  return PolygonsUnion(Offset.Result,Result,false);
 }
 /** 沿已合并的外边与内孔铺设人行道；端面保持敞开，转角共用斜接顶点。 */
 bool MakeSidewalks(TArray<FSource>& Sources,const TArray<int32>& Group,
  const TArray<FGeneralPolygon2d>& Boundary,const TArray<FGeneralPolygon2d>& WithCurbs)
 {
  if(!Group.ContainsByPredicate([&](int32 Index){return Sources[Index].Actor->Sidewalk.bEnabled;})) return true;
  /** 将每段外边归给实际提供路面的道路，按该道路的行进方向读取侧宽。 */
  const auto AddLoop=[&](const FPolygon2d& Outline)
  {
   // 并集会简化共线点。在宽度或材质的归属边界处分段，保留直线接长时的两端设置。
   TArray<FVector2d> Vertices;
   for(int32 I=0;I<Outline.VertexCount();++I)
   {
    const FVector2d A=Outline[I],B=Outline[(I+1)%Outline.VertexCount()],Delta=B-A;
    const double Length=Delta.Length();
    if(Length<.001) continue;
    const FVector2d Axis=Delta/Length;
    TArray<double> Cuts;
    const auto Collect=[&](const FPolygon2d& BoundaryLoop)
    {
     for(FVector2d P:BoundaryLoop.GetVertices())
     {
      const double T=(P-A).Dot(Axis);
      if(T>.01 && T<Length-.01 && (P-A-Axis*T).SquaredLength()<.0001) Cuts.Add(T);
     }
    };
    if(Group.Num()>1) for(int32 Index:Group) for(const auto& Part:Sources[Index].Surface)
    {
     Collect(Part.GetOuter());for(const auto& Hole:Part.GetHoles()) Collect(Hole);
    }
    Cuts.Sort();Vertices.Add(A);
    for(double T:Cuts) if((A+Axis*T-Vertices.Last()).SquaredLength()>.0001) Vertices.Add(A+Axis*T);
   }
   const FPolygon2d Loop(Vertices);
   const int32 Count=Loop.VertexCount();
   TArray<int32> Owners;Owners.Init(INDEX_NONE,Count);
   TArray<double> Widths;Widths.Init(0.,Count);
   TArray<FVector2d> Normals;Normals.SetNum(Count);
   for(int32 I=0;I<Count;++I)
   {
    const FVector2d A=Loop[I],B=Loop[(I+1)%Count],Mid=(A+B)*.5;
    const FVector2d Delta=(B-A).GetSafeNormal();
    Normals[I]=FVector2d(Delta.Y,-Delta.X);
    double Best=TNumericLimits<double>::Max();
    for(int32 Index:Group) for(const auto& Part:Sources[Index].Surface)
    {
     int Hole,Edge;double Along;
     const double Dist=Part.DistanceSquared(Mid,Hole,Edge,Along);
     if(Dist<Best) { Best=Dist;Owners[I]=Index; }
    }
    const FSource& S=Sources[Owners[I]];
    double Distance;FVector Tangent;const FVector Center=Closest(S,Mid,Distance,&Tangent);
    // 原路首尾的横边不铺人行道，连接片纵边仍延伸到相邻道路。
    bool bCap=false;
    for(int32 End=0;End<2;++End)
    {
     const FVector P=End ? S.Path.Last() : S.Path[0];
     const FVector Dir=(P-(End ? S.Path[S.Path.Num()-2] : S.Path[1])).GetSafeNormal2D();
     bCap |= FMath::Abs((Mid.X-P.X)*Dir.X+(Mid.Y-P.Y)*Dir.Y)<.02 &&
      Normals[I].Dot(FVector2d(Dir.X,Dir.Y))>.999;
    }
    if(bCap) continue;
    // 用最近的有向路径段判定左右，端点短桥也沿原道路的朝向延续。
    const bool bRight=Tangent.X*(Mid.Y-Center.Y)-Tangent.Y*(Mid.X-Center.X)>0;
    const double Walk=S.Actor->Sidewalk.WidthCm(bRight);
    if(Walk>0.) Widths[I]=Walk+(S.Actor->bGenerateCurb ? S.Actor->CurbWidth*100. : 0.);
   }
   /** 为凸角填补相邻外缘间的空隙，超长斜接改为斜切。凹角通过布尔并集裁去重叠。 */
   const auto AddPatch=[&](int32 Owner,TArray<FVector2d> Points)
   {
    FPolygon2d Polygon(Points);
    if(FMath::Abs(Polygon.SignedArea())<.0001) return;
    if(Polygon.IsClockwise()) Polygon.Reverse();
    Sources[Owner].Walk.Emplace(Polygon);
   };
   for(int32 I=0;I<Count;++I)
   {
    if(Widths[I]<=0.) continue;
    const int32 Next=(I+1)%Count;
    const FVector2d A=Loop[I],B=Loop[Next],N=Normals[I],M=Normals[Next];
    AddPatch(Owners[I],{A,B,B+N*Widths[I],A+N*Widths[I]});
    const double Cross=N.X*M.Y-N.Y*M.X;
    if(Widths[Next]<=0. || Cross<=.00001) continue;
    const FVector2d P=B+N*Widths[I],Q=B+M*Widths[Next];
    const FVector2d Axis(-N.Y,N.X);
    const FVector2d Miter=P+Axis*((Widths[Next]-N.Dot(M)*Widths[I])/Cross);
    if((Miter-B).Length()<=4.*FMath::Max(Widths[I],Widths[Next]) &&
       (Miter-P).Dot(Axis)>=0 && (Miter-Q).Dot(FVector2d(-M.Y,M.X))<=0)
     AddPatch(Owners[I],{B,P,Miter,Q});
    else AddPatch(Owners[I],{B,P,Q});
   }
  };
  for(const auto& Part:Boundary)
  {
   AddLoop(Part.GetOuter());
   for(const auto& Hole:Part.GetHoles()) AddLoop(Hole);
  }
  TArray<FGeneralPolygon2d> Assigned;
  for(int32 Index:Group)
  {
   FSource& S=Sources[Index];
   if(S.Walk.IsEmpty()) continue;
   TArray<FGeneralPolygon2d> Merged,Outside;
   if(!PolygonsUnion(S.Walk,Merged,false) || !PolygonsDifference(Merged,WithCurbs,Outside)) return false;
   S.Walk.Reset();
   if(!PolygonsDifference(Outside,Assigned,S.Walk)) return false;
   Assigned.Append(S.Walk);
  }
  return true;
 }
 /** 按水平条带扫描真实轮廓与孔洞，斜边处的分辨率为 0.20 米。 */
 TArray<FBox> GrassFootprint(const FSource& Source)
 {
  TArray<FBox> Boxes;
  // 路缘外侧预留 0.85 米，容纳草片从生成点向四周伸出的宽度。
  TArray<FGeneralPolygon2d> ExpandedGrassBoundary;
  TArray<FGeneralPolygon2d> Paved=Source.Expanded;
  Paved.Append(Source.Walk);
  const bool bExpanded = PolygonsOffset(85.0, Paved, ExpandedGrassBoundary, false, 4., EPolygonOffsetJoinType::Miter);
  for (const FGeneralPolygon2d& Polygon : (bExpanded ? ExpandedGrassBoundary : Paved))
  {
   const auto Bounds = Polygon.GetOuter().Bounds();
   const double Height = Bounds.Max.Y - Bounds.Min.Y;
   const int32 Rows = FMath::Clamp(FMath::CeilToInt(Height / 20.0), 1, 4096);
   for (int32 Row = 0; Row < Rows; ++Row)
   {
    const double Bottom = Bounds.Min.Y + Height * Row / Rows;
    const double Top = Bounds.Min.Y + Height * (Row + 1) / Rows;
    const double Y = (Bottom + Top) * 0.5;
    TArray<double> Cuts;
    auto AddIntersections = [&](const FPolygon2d& Loop)
    {
     for (int32 I = 0; I < Loop.VertexCount(); ++I)
     {
      const FVector2d A = Loop[I], B = Loop[(I + 1) % Loop.VertexCount()];
      if ((A.Y > Y) != (B.Y > Y))
       Cuts.Add(FMath::Lerp(A.X, B.X, (Y - A.Y) / (B.Y - A.Y)));
     }
    };
    AddIntersections(Polygon.GetOuter());
    for (const FPolygon2d& Hole : Polygon.GetHoles()) AddIntersections(Hole);
    Cuts.Sort();
    for (int32 I = 1; I < Cuts.Num(); I += 2)
    {
     double Distance;
     const double Left = Cuts[I-1], Right = Cuts[I];
     const double Z1 = Closest(Source, FVector2d(Left,Y),Distance).Z;
     const double Z2 = Closest(Source, FVector2d(Right,Y),Distance).Z;
     FBox Box(FVector(Left,Bottom,FMath::Min(Z1,Z2)-Source.Actor->RoadDepth*100.-120.),
              FVector(Right,Top,FMath::Max(Z1,Z2)+100.));
     if (!Boxes.IsEmpty() && Boxes.Last().Max.Y == Bottom &&
         Boxes.Last().Min.Equals(FVector(Left,Boxes.Last().Min.Y,Box.Min.Z),0.01) &&
         Boxes.Last().Max.Equals(FVector(Right,Bottom,Box.Max.Z),0.01))
      Boxes.Last().Max.Y = Top;
     else Boxes.Add(Box);
    }
   }
  }
  return Boxes;
 }
 /** 判断重叠处的高度是否属于同一层；不以Actor原点高度代替实际斜坡高度。 */
 bool Compatible(const FSource& A,const FSource& B)
 {
  const double Limit=FMath::Min(A.Actor->ConnectHeight,B.Actor->ConnectHeight)*100.+.01;
  const double Width=(A.Actor->RoadWidth+B.Actor->RoadWidth)*50.;
  bool bContact=false;
  for(int32 Side=0;Side<2;++Side)
  {
   const FSource& X=Side?B:A;const FSource& Y=Side?A:B;
   for(int32 I=1;I<X.Path.Num();++I)
   {
    const int32 Steps=FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(X.Path[I-1],X.Path[I])/FMath::Max(10.,Width*.5)),1,512);
    for(int32 K=0;K<=Steps;++K)
    {
     const FVector P=FMath::Lerp(X.Path[I-1],X.Path[I],double(K)/Steps);double Distance;
     const FVector Q=Closest(Y,FVector2d(P.X,P.Y),Distance);
     if(Distance<=Width+.01) { if(FMath::Abs(P.Z-Q.Z)>Limit) return false;bContact=true; }
    }
   }
  }
  return bContact;
 }
 /** 为端点和另一条道路之间的短间隙补充连接片，原始编辑点保持不动。 */
 bool Bridge(FSource& A,const FSource& B,bool bApply)
 {
  bool bConnected=false;
  for(int32 End=0;End<2;++End)
  {
   const FVector P=End?A.Path.Last():A.Path[0];double Distance;
   const FVector Q=Closest(B,FVector2d(P.X,P.Y),Distance);
   const double Range=FMath::Min(A.Actor->ConnectDistance,B.Actor->ConnectDistance)*100.;
   if(Distance>B.Actor->RoadWidth*50.+Range || FMath::Abs(P.Z-Q.Z)>FMath::Min(A.Actor->ConnectHeight,B.Actor->ConnectHeight)*100.+.01) continue;
   bConnected=true;
   if(bApply && Distance>.01)
   {
    TArray<FGeneralPolygon2d> Patch;
    if(Footprint({P,Q},A.Actor->RoadWidth*50.,Patch)) A.Surface.Append(Patch);
   }
  }
  return bConnected;
 }
 /** 只填充来自不同道路边界的凹角；使用相切圆弧扩大路面，保持独立道路转角不变。 */
 bool RoundJunctions(TArray<FSource>& Sources,const TArray<int32>& Group)
 {
  bool bEnabled=false;for(int32 Index:Group) bEnabled|=Sources[Index].Actor->JunctionSmoothing>0.;
  if(!bEnabled || Group.Num()<2) return true;
  TArray<FGeneralPolygon2d> All,Boundary;
  for(int32 Index:Group) All.Append(Sources[Index].Surface);
  if(!PolygonsUnion(All,Boundary,false)) return false;
  // 用原始轮廓判定边界归属，后续新增圆角不参与归属判定。
  const TArray<FSource> Original=Sources;
  /** 查找边界采样点所属的道路，避免圆滑同一路径自身的折角。 */
  const auto OwnerAt=[&](FVector2d Point)
  {
   int32 Owner=INDEX_NONE;double Best=.01;
   for(int32 Index:Group) for(const FGeneralPolygon2d& Polygon:Original[Index].Surface)
   {
    int Hole,Segment;double T;const double Distance=Polygon.DistanceSquared(Point,Hole,Segment,T);
    if(Distance<Best) { Best=Distance;Owner=Index; }
   }
   return Owner;
  };
  /** 对外边界与孔洞的路面凹角添加独立圆弧填充片，最终统一并集去除重叠。 */
  const auto RoundLoop=[&](const FPolygon2d& Loop)
  {
   const auto& Vertices=Loop.GetVertices();const int32 Count=Vertices.Num();
   for(int32 I=0;I<Count;++I)
   {
    const FVector2d P=Vertices[I],Before=Vertices[(I+Count-1)%Count]-P,After=Vertices[(I+1)%Count]-P;
    const double L=Before.Length(),R=After.Length();if(L<.01 || R<.01) continue;
    const FVector2d U=Before/L,V=After/R;
    if(U.X*V.Y-U.Y*V.X<=.0001) continue;
    const int32 A=OwnerAt(P+U*FMath::Min(L*.25,1.)),B=OwnerAt(P+V*FMath::Min(R*.25,1.));
    if(A==INDEX_NONE || B==INDEX_NONE || A==B) continue;
    const double Requested=FMath::Max(Sources[A].Actor->JunctionSmoothing,Sources[B].Actor->JunctionSmoothing)*100.;
    const double Cut=FMath::Min3(Requested,L*.45,R*.45);if(Cut<.01) continue;
    const double Cosine=FMath::Clamp(U.X*V.X+U.Y*V.Y,-1.,1.);
    const double CosHalf=FMath::Sqrt((1.+Cosine)*.5);if(CosHalf<.001) continue;
    const FVector2d Center=P+(U+V)/(2.*CosHalf)*(Cut/CosHalf);
    const FVector2d Start=P+U*Cut,End=P+V*Cut,RA=Start-Center,RB=End-Center;
    const double Angle=FMath::Atan2(RA.X*RB.Y-RA.Y*RB.X,RA.X*RB.X+RA.Y*RB.Y);
    const double Radius=RA.Length(),StartAngle=FMath::Atan2(RA.Y,RA.X);
    const int32 Steps=FMath::Clamp(FMath::CeilToInt(FMath::Abs(Angle)*Radius/20.),4,64);
    TArray<FVector2d> Patch={P,Start};
    for(int32 Step=1;Step<Steps;++Step)
    {
     const double T=StartAngle+Angle*double(Step)/Steps;
     Patch.Emplace(Center.X+Radius*FMath::Cos(T),Center.Y+Radius*FMath::Sin(T));
    }
    Patch.Add(End);FPolygon2d Polygon(Patch);if(Polygon.IsClockwise()) Polygon.Reverse();
    Sources[FMath::Min(A,B)].Surface.Emplace(Polygon);
   }
  };
  for(const FGeneralPolygon2d& Polygon:Boundary)
  { RoundLoop(Polygon.GetOuter());for(const FPolygon2d& Hole:Polygon.GetHoles()) RoundLoop(Hole); }
  return true;
 }
 /** 所有分区使用相同的连续高度场，连接处不会出现双层路面。 */
 double Height(const TArray<FSource>& Sources,const TArray<int32>& Group,FVector2d P,bool bWalkTop=false)
 {
  double Sum=0,Weights=0;
  for(int32 Index:Group)
  {
   double D;const FVector Q=Closest(Sources[Index],P,D);
   const double W=1./FMath::Square(FMath::Max(1.,D));Sum+=W*(Q.Z+(bWalkTop ? Sources[Index].Actor->CurbHeight*100. : 0.));Weights+=W;
  }
  return Weights>0?Sum/Weights:0;
 }
 /** 在最终道路坡线及桥面上等距取点，底座保持竖直，车行长臂指向道路中心。 */
 void UpdateLamps(FSource& Source,const TArray<FSource>& Sources,const TArray<int32>& Group)
 {
  ALxPolylineRoadActor& Road=*Source.Actor;
  const FLxRoadLampSettings& Settings=Road.LampSettings;
  TArray<FTransform> Poses;
  if(Settings.Side!=ELxRoadLampSide::None && Source.Path.Num()>=2)
  {
   double Length=0.;
   for(int32 I=1;I<Source.Path.Num();++I) Length+=FVector::Distance(Source.Path[I-1],Source.Path[I]);
   const double Spacing=Settings.Spacing*100.;
   double Next=FMath::Min(Length,Spacing)*.5;
   double Start=0.;
   for(int32 I=1;I<Source.Path.Num();++I)
   {
    const FVector A=Source.Path[I-1],B=Source.Path[I];
    const double Segment=FVector::Distance(A,B);
    if(Segment<UE_SMALL_NUMBER) continue;
    const FVector Right=FVector::CrossProduct(FVector::UpVector,B-A).GetSafeNormal();
    for(;Next<=Start+Segment && Length-Next>=36.5;Next+=Spacing)
    {
     const FVector Center=FMath::Lerp(A,B,(Next-Start)/Segment);
     for(bool bRight:{false,true})
     {
      if((bRight && Settings.Side==ELxRoadLampSide::Left) || (!bRight && Settings.Side==ELxRoadLampSide::Right)) continue;
      const FVector Out=bRight ? Right : -Right;
      const double Walk=Road.Sidewalk.WidthCm(bRight);
      // 灯座宽约 0.73 米。足宽步道靠近路缘布置，无步道或极窄步道时在铺面边缘落脚。
      const bool bOnWalk=Walk>=73.;
      const double Offset=bOnWalk ? Road.RoadWidth*50.+(Road.bGenerateCurb ? Road.CurbWidth*100. : 0.)+FMath::Min(45.,Walk*.5)
                                  : FMath::Max(0.,Road.RoadWidth*50.-40.);
      FVector P=Center+Out*Offset;
      const FVector2d XY(P.X,P.Y);
      if(bOnWalk && !Source.Walk.ContainsByPredicate([&](const FGeneralPolygon2d& Poly){return Poly.Contains(XY);})) continue;
      bool bAtJunction=false;
      for(int32 Other:Group)
      {
       if(Sources[Other].Actor==&Road) continue;
       double Distance;
       Closest(Sources[Other],XY,Distance);
       if(Distance<Sources[Other].Actor->RoadWidth*50.+40.) { bAtJunction=true; break; }
      }
      if(bAtJunction) continue;
      P.Z=Height(Sources,Group,XY,bOnWalk);
      Poses.Emplace(Out.Rotation(),P);
     }
    }
    Start+=Segment;
   }
  }
  Road.LampInstances->ApplyLayout(Poses,Settings.Kind);
 }
 /** 对轮廓边分段，使斜坡和圆滑转角共享足够的高度采样。 */
 FPolygon2d DenseLoop(const FPolygon2d& Loop)
 {
  // 布尔交点和圆弧切点可能留下近重复或极短边，先清理再细分，避免约束边恢复失败。
  TArray<FVector2d> Points;const auto& V=Loop.GetVertices();
  for(int32 I=0;I<V.Num();++I)
  {
   const FVector2d A=V[I],B=V[(I+1)%V.Num()];
   const int32 Steps=FMath::Clamp(FMath::CeilToInt((B-A).Length()/100.),1,1024);
   for(int32 K=0;K<Steps;++K) Points.Add(FMath::Lerp(A,B,double(K)/Steps));
  }
  return FPolygon2d(Points);
 }
 /** 退化交点先通过平面线段图焊接、分裂，再恢复完整边界约束；保留孔洞及内部高度采样点。 */
 bool RepairTriangulation(const FGeneralPolygon2d& Polygon,FConstrainedDelaunay2d& Tri)
 {
  FArrangement2d Arrangement(100.);Arrangement.VertexSnapTol=.01;
  Arrangement.Insert(Polygon.GetOuter(),0);
  for(const FPolygon2d& Hole:Polygon.GetHoles()) Arrangement.Insert(Hole,1);
  for(const FVector2d& Point:Tri.Vertices) Arrangement.Insert(Point);
  TArray<FIndex3i> Triangles;
  if(!Arrangement.TriangulateWithBoundaryAndHoles(Triangles,0,1)) return false;
  TArray<FVector2d> Vertices;Vertices.SetNum(Arrangement.Graph.MaxVertexID());
  for(int32 Index:Arrangement.Graph.VertexIndices()) Vertices[Index]=Arrangement.Graph.GetVertex(Index);
  double Area=0.;
  for(const FIndex3i& Triangle:Triangles)
  {
   const FVector2d A=Vertices[Triangle.A],B=Vertices[Triangle.B],C=Vertices[Triangle.C];
   Area+=FMath::Abs((B.X-A.X)*(C.Y-A.Y)-(B.Y-A.Y)*(C.X-A.X))*.5;
  }
  double Expected=FMath::Abs(Polygon.GetOuter().SignedArea());
  for(const FPolygon2d& Hole:Polygon.GetHoles()) Expected-=FMath::Abs(Hole.SignedArea());
  // 拒绝残缺网格；面积校验避免容错过程中误填孔洞或漏掉路面。
  if(FMath::Abs(Area-Expected)>FMath::Max(1.,Expected*.00001)) return false;
  Tri.Vertices=MoveTemp(Vertices);Tri.Triangles=MoveTemp(Triangles);return true;
 }
 /** 对含洞多边形三角化并挤出；内部人工分区不生成侧壁，碰撞只在正式阶段生成。 */
 bool Extrude(const TArray<FGeneralPolygon2d>& Polygons,const TArray<FGeneralPolygon2d>& GlobalBoundary,
  const TArray<FSource>& Sources,const TArray<int32>& Group,const ALxPolylineRoadActor& Actor,
  double Top,double Bottom,FMesh& Mesh,TArray<TArray<FVector>>& Hulls,bool bCollision,FGround& Ground,
  TMap<FVector2D,double>& Footings,const TArray<FGeneralPolygon2d>& Openings,bool bDeck,bool bWalkTop)
 {
  const FTransform Transform=Actor.GetActorTransform();
  const FOutlineIndex WallOutline(GlobalBoundary);
  // 桥台边界同时约束顶底面和碰撞，避免长三角形横穿桥下空间。
  const auto OpeningDistanceSquared=[&](const FVector2D& XY)
  {
   double D=TNumericLimits<double>::Max();
   for(const FGeneralPolygon2d& Opening:Openings)
   {
    int Hole,Edge;double T;
    D=FMath::Min(D,Opening.DistanceSquared(XY,Hole,Edge,T));
   }
   return D;
  };
  // 底面、外墙和正式碰撞共用同一底标高，低侧延伸到地表以下两厘米。
  const auto BottomAt=[&](const FVector2D& XY,double Base)
  {
   const double Nominal=Base+Bottom;
   if(bDeck || !Actor.bFollowTerrain) return Nominal;
   const double Terrain=Ground.At(XY);
   Footings.Add(XY,Terrain);
   const bool bSeat=OpeningDistanceSquared(XY)<=100.*100.;
   const double SeatBase=bSeat ? FMath::Min(Nominal,Base-80.) : Nominal;
   return Terrain==FGround::Missing ? SeatBase : FMath::Min(SeatBase,Terrain-(bSeat ? 30. : 2.));
  };
  for(const FGeneralPolygon2d& Polygon:Polygons)
  {
   FPolygon2d Outer=Polygon.GetOuter();
   // 用相对坐标计算布尔裁剪碎片的底和高，避免远离原点时的面积相消。
   if(Outer.VertexCount()==3 && Polygon.GetHoles().IsEmpty())
   {
    const FVector2d AB=Outer[1]-Outer[0], AC=Outer[2]-Outer[0];
    const double Base=FMath::Max3(AB.Length(),AC.Length(),(AC-AB).Length());
    if(FMath::Abs(AB.X*AC.Y-AB.Y*AC.X)<=.001*Base) continue;
   }
   Outer.Simplify(.001,.001);
   FGeneralPolygon2d Clean(Outer),Dense(DenseLoop(Outer));
   for(FPolygon2d Hole:Polygon.GetHoles())
   {
    Hole.Simplify(.001,.001);
    Clean.AddHole(Hole);
    Dense.AddHole(DenseLoop(Hole));
   }
   FConstrainedDelaunay2d Tri;Tri.Add(Dense);
   // 细分只在线段内插入共线点，内外判定可复用细分前的轮廓。
   const auto Bounds=Clean.GetOuter().Bounds();
   TPointHashGrid2<int32,double> InteriorPoints(1.,INDEX_NONE);
   for(int32 Index:Group) for(const FVector P:Sources[Index].Path)
   {
    const FVector2d XY(P.X,P.Y);int Hole,Segment;double T;
    if(!Bounds.Contains(XY) || !Clean.Contains(XY) || Clean.DistanceSquared(XY,Hole,Segment,T)<=.01) continue;
    // 轮廓距离已排除所有边界顶点，只需检查已插入的中心线点。
    const auto Near=InteriorPoints.FindNearestInRadius(XY,.1,[&](int32 Id){return (Tri.Vertices[Id]-XY).SquaredLength();});
    if(Near.Key==INDEX_NONE) InteriorPoints.InsertPointUnsafe(Tri.Vertices.Add(XY),XY);
   }
   if(!Tri.Triangulate() && !RepairTriangulation(Dense,Tri))
   {
    UE_LOG(LogTemp,Warning,TEXT("折线道路三角化失败 道路=%s 分区=%s 面积=%.9g 外点=%d 洞=%d 首点=%s"),*Actor.GetPathName(),bWalkTop?TEXT("人行道"):(Mesh.CurbOutline?TEXT("边石"):TEXT("路面")),Polygon.GetOuter().SignedArea(),Polygon.GetOuter().VertexCount(),Polygon.GetHoles().Num(),Outer.VertexCount() ? *Outer[0].ToString() : TEXT("无"));
    return false;
   }
   // 相邻三角形复用顶、底标高。网格、材质槽和正式凸包继续沿用原来的三角形及绕序。
   TArray<FVector2D> Elevations;
   Elevations.SetNumUninitialized(Tri.Vertices.Num());
   TBitArray<> Computed(false,Tri.Vertices.Num());
   for(const FIndex3i& T:Tri.Triangles)
   {
    FVector P[3],Q[3];
    for(int32 K=0;K<3;++K)
    {
     const int32 Id=T[K];
     const FVector2d XY=Tri.Vertices[Id];
     if(!Computed[Id])
     {
      const double Base=Height(Sources,Group,XY);
      Elevations[Id]=FVector2D((bWalkTop ? Height(Sources,Group,XY,true) : Base)+Top,BottomAt(XY,Base));
      Computed[Id]=true;
     }
     P[K]=FVector(XY,Elevations[Id].X); Q[K]=FVector(XY,Elevations[Id].Y);
    }
    Mesh.Triangle(P[0],P[1],P[2],FVector::UpVector,Transform);Mesh.Triangle(Q[0],Q[1],Q[2],-FVector::UpVector,Transform);
    // 布尔端面会留下亚毫米薄三角形；它们仅保留视觉，不提交退化凸包给 Chaos。
    const FVector2D AB(P[1]-P[0]), AC(P[2]-P[0]);
    const double Longest=FMath::Max3(AB.Size(),AC.Size(),(AC-AB).Size());
    if(bCollision && FMath::Abs(AB.X*AC.Y-AB.Y*AC.X)>Longest*.1
     && FMath::Max3(P[0].Z-Q[0].Z,P[1].Z-Q[1].Z,P[2].Z-Q[2].Z)>.1)
    {
     TArray<FVector> Hull;
     for(int32 K=0;K<3;++K) { Hull.Add(Transform.InverseTransformPosition(P[K]));Hull.Add(Transform.InverseTransformPosition(Q[K])); }
     Hulls.Add(MoveTemp(Hull));
    }
   }
   /** 仅沿实际边界生成侧面，孔洞也按真实边界保留。 */
   const auto Walls=[&](const FPolygon2d& Loop)
   {
    const auto& V=Loop.GetVertices();
    for(int32 I=0;I<V.Num();++I)
    {
     const FVector2d A=V[I],B=V[(I+1)%V.Num()],Mid=(A+B)*.5;
     FSegmentTree3::FSegment Edge;
     const bool bBoundary=WallOutline.Nearest(Mid,Edge) && Edge.Segment.DistanceSquared(FVector(Mid,0.))<.01;
     const bool bAbutment=!bBoundary && !bDeck && OpeningDistanceSquared(Mid)<.01;
     if(!bBoundary && !bAbutment) continue;
     const double WallTop=bAbutment ? Bottom : Top;
     const FVector P(A.X,A.Y,Height(Sources,Group,A,!bAbutment && bWalkTop)+WallTop),
      Q(B.X,B.Y,Height(Sources,Group,B,!bAbutment && bWalkTop)+WallTop);
     const FVector R(B.X,B.Y,BottomAt(B,Height(Sources,Group,B))),S(A.X,A.Y,BottomAt(A,Height(Sources,Group,A))),Normal(Q.Y-P.Y,P.X-Q.X,0);
     Mesh.Triangle(P,Q,R,Normal,Transform);Mesh.Triangle(P,R,S,Normal,Transform);
    }
   };
   Walls(Dense.GetOuter());for(const auto& Hole:Dense.GetHoles()) Walls(Hole);
  }
  return true;
 }
 /** 首尾开口切除路缘石，仅切除端面外侧的窄条，保留侧边石。 */
 void OpenEnds(const FSource& Source,TArray<FGeneralPolygon2d>& Curbs)
 {
  if(Source.Actor->bCapEnds) return;
  TArray<FGeneralPolygon2d> Cuts;
  for(int32 End=0;End<2;++End)
  {
   const FVector P=End?Source.Path.Last():Source.Path[0];
   const FVector D=(P-(End?Source.Path[Source.Path.Num()-2]:Source.Path[1])).GetSafeNormal2D();
   const FVector R(-D.Y,D.X,0);const double Width=Source.Actor->RoadWidth*50.-.01,Length=Source.Actor->CurbWidth*400.+1.;
   TArray<FVector2d> V;
   for(const FVector Q:{P-R*Width-D*.01,P+R*Width-D*.01,P+R*Width+D*Length,P-R*Width+D*Length}) V.Emplace(Q.X,Q.Y);
   FPolygon2d Poly(V);if(Poly.IsClockwise()) Poly.Reverse();Cuts.Emplace(Poly);
  }
  TArray<FGeneralPolygon2d> Result;if(PolygonsDifference(Curbs,Cuts,Result)) Curbs=MoveTemp(Result);
 }
}

ULxPolylineRoadHandleComponent::ULxPolylineRoadHandleComponent()
{
 PrimaryComponentTick.bCanEverTick=false;
#if WITH_EDITORONLY_DATA
 bIsEditorOnly=true;
#endif
}
ALxPolylineRoadActor::ALxPolylineRoadActor()
{
 static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> SurfaceAsset(TEXT("/CoastalRoad/材质/白砂岩石板.白砂岩石板"));
 static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> EdgeAsset(TEXT("/CoastalRoad/材质/白砂岩长条.白砂岩长条"));
 RoadMaterial=SurfaceAsset.Get();CurbMaterial=EdgeAsset.Get();
 PrimaryActorTick.bCanEverTick=false;
 RoadMesh=CreateDefaultSubobject<ULxCompactProceduralMeshComponent>(TEXT("RoadMesh"));SetRootComponent(RoadMesh);
 RoadMesh->bUseComplexAsSimpleCollision=false;RoadMesh->SetCollisionProfileName(TEXT("BlockAll"));
 OptimizedMesh=CreateDefaultSubobject<ULxGeneratedMeshRenderComponent>(TEXT("OptimizedMesh"));OptimizedMesh->SetupAttachment(RoadMesh);
 LampInstances=CreateDefaultSubobject<ULxRoadLampsComponent>(TEXT("RoadLamps"));
 LampInstances->SetupAttachment(RoadMesh);
 Handles=CreateDefaultSubobject<ULxPolylineRoadHandleComponent>(TEXT("Handles"));
}
void ALxPolylineRoadActor::NormalizeParameters()
{
 using namespace LxPolylineRoad;
 Sidewalk.Normalize();
 LampSettings.Spacing=Meters(LampSettings.Spacing,1.f);
 BridgeMinDepth=Meters(BridgeMinDepth,.10f);BridgeMinLength=Meters(BridgeMinLength,1.f);
 PointCount=FMath::Clamp(PointCount,2,128);NewPointSpacing=Meters(NewPointSpacing,.01f);
 JunctionSmoothing=Meters(JunctionSmoothing,0);CornerSmoothing=Meters(CornerSmoothing,0);RoadWidth=Meters(RoadWidth,.1f);RoadDepth=Meters(RoadDepth,.01f);
 CurbWidth=Meters(CurbWidth,.01f);CurbHeight=Meters(CurbHeight,.01f);ConnectDistance=Meters(ConnectDistance,0);ConnectHeight=Meters(ConnectHeight,0);
 if(PointsMeters.IsEmpty()) PointsMeters.Add(FVector::ZeroVector);
 while(PointsMeters.Num()<PointCount)
 {
  FVector Direction=PointsMeters.Num()>1?(PointsMeters.Last()-PointsMeters[PointsMeters.Num()-2]).GetSafeNormal():FVector::ForwardVector;
  if(Direction.IsNearlyZero()) Direction=FVector::ForwardVector;
  PointsMeters.Add(PointsMeters.Last()+Direction*NewPointSpacing);
 }
 PointsMeters.SetNum(PointCount);
 for(FVector& P:PointsMeters) for(int32 K=0;K<3;++K)
 { P[K]=FMath::IsFinite(P[K])?FMath::RoundToDouble(FMath::Clamp(P[K],-100000.,100000.)*100.)/100.:0.; }
}
FVector ALxPolylineRoadActor::GetRoadHandleLocation(int32 Index) const
{
 if(!PointsMeters.IsValidIndex(Index)) return GetActorLocation();
 if(bFollowTerrain && TerrainHandles.IsValidIndex(Index)) return TerrainHandles[Index];
 return GetActorTransform().TransformPosition(PointsMeters[Index]*100.);
}
TArray<FVector> ALxPolylineRoadActor::BuildWorldPath(LxPolylineRoad::FGround& Ground,TArray<FIntPoint>* OutBridgeSpans,TArray<int32>* OutStations)
{
 using namespace LxPolylineRoad;
 TArray<FIntPoint> Knots;
 TArray<FVector> Path=Sample(*this,Knots);
 TerrainHandles.Reset();
 if(!bFollowTerrain)
 {
  TerrainOriginZ=FGround::Missing;
  LockedGroundHeights.Reset();
  AutoBridgeBases.Reset();
  return Path;
 }
 const FTransform& Transform=GetActorTransform();
 const double Origin=Transform.GetLocation().Z;
 if(TerrainOriginZ==FGround::Missing) TerrainOriginZ=Origin;
 const double Lift=Origin-TerrainOriginZ;
 const bool bLifted=FMath::Abs(Lift)>=.5;
 const auto HasDesignedNeighbor=[this](int32 Index)
 {
  return (PointsMeters.IsValidIndex(Index-1) && PointsMeters[Index-1].Z!=0.) ||
   (PointsMeters.IsValidIndex(Index+1) && PointsMeters[Index+1].Z!=0.);
 };
 if(!bAutoBridge) AutoBridgeBases.Reset();
 for(auto It=LockedGroundHeights.CreateIterator();It;++It)
  if(!PointsMeters.IsValidIndex(It.Key()) || (!bLifted && PointsMeters[It.Key()].Z==0. &&
   !(bAutoBridge && HasDesignedNeighbor(It.Key())))) It.RemoveCurrent();
 for(const FVector& Point:PointsMeters) TerrainHandles.Add(Transform.TransformPosition(Point*100.));
 if(Path.Num()<2) return Path;

 TArray<double> Stations={0.};
 for(int32 I=1;I<Path.Num();++I) Stations.Add(Stations.Last()+FVector::Dist2D(Path[I],Path[I-1]));
 TArray<bool> Manual;
 for(const FIntPoint& Knot:Knots)
 {
  const int32 I=Knot.Y;
  const FVector Prev=Path[FMath::Max(0,I-1)],Next=Path[FMath::Min(I+1,Path.Num()-1)];
  const FVector Direction=(Path[I]-Prev).GetSafeNormal2D()+(Next-Path[I]).GetSafeNormal2D();
  const bool bDesigned=bLifted || PointsMeters[Knot.X].Z!=0.;
  Manual.Add(bDesigned);
  double Base=FGround::Missing;
  if(const double* Locked=LockedGroundHeights.Find(Knot.X)) Base=*Locked;
  else
  {
   const double* BridgeBase=AutoBridgeBases.Find(Knot.X);
   const bool bKeepBridgeBase=BridgeBase && (bDesigned || HasDesignedNeighbor(Knot.X));
   Base=bKeepBridgeBase ? *BridgeBase : SectionGround(*this,Path[I],Direction,Ground);
   if((bDesigned || bKeepBridgeBase) && Base!=FGround::Missing) LockedGroundHeights.Add(Knot.X,Base);
  }
  FVector& Handle=TerrainHandles[Knot.X];
  if(Base!=FGround::Missing) Handle.Z=Base+2.+(Handle.Z-TerrainOriginZ);
 }
 const TArray<double> Tangents=GradeTangents(Knots,Stations,TerrainHandles);
 TArray<FVector> Result;
 TArray<bool> DesignedSamples;
 TArray<int32> HandleStations;
 int32 Span=0;
 for(int32 I=0;I+1<Path.Num();++I)
 {
  if(I==Knots[Span+1].Y) ++Span;
  const FIntPoint A=Knots[Span],B=Knots[Span+1];
  if(I==A.Y) HandleStations.Add(Result.Num());
  const double Length=Stations[B.Y]-Stations[A.Y];
  const int32 Steps=FMath::Clamp(FMath::CeilToInt((Stations[I+1]-Stations[I])/100.),1,1024);
  for(int32 K=0;K<Steps;++K)
  {
   const double Alpha=double(K)/Steps;
   FVector P=FMath::Lerp(Path[I],Path[I+1],Alpha);
   if(Manual[Span] || Manual[Span+1])
   {
    const double T=(FMath::Lerp(Stations[I],Stations[I+1],Alpha)-Stations[A.Y])/FMath::Max(.01,Length);
    P.Z=FMath::CubicInterp(TerrainHandles[A.X].Z,Tangents[Span]*Length,TerrainHandles[B.X].Z,Tangents[Span+1]*Length,T);
   }
   else if(K==0 && I==A.Y) P.Z=TerrainHandles[A.X].Z;
   else
   {
    const FVector Next=Path[I+1]-Path[I];
    FVector Direction=Next.GetSafeNormal2D();
    if(K==0 && I>0) Direction+=(Path[I]-Path[I-1]).GetSafeNormal2D();
    const double Base=SectionGround(*this,P,Direction,Ground);
    if(Base!=FGround::Missing) P.Z=Base+2.+(P.Z-Origin);
   }
   DesignedSamples.Add(Manual[Span] || Manual[Span+1]);
   Result.Add(P);
  }
 }
 FVector End=Path.Last();
 End.Z=TerrainHandles[Knots.Last().X].Z;
 HandleStations.Add(Result.Add(End));
 if(OutStations) *OutStations=HandleStations;
 DesignedSamples.Add(Manual.Last() || Manual[Manual.Num()-2]);
 TArray<FIntPoint> Spans;
 if(bAutoBridge)
 {
  Spans=LxRoadBridge::FindSpans(*this,Result,DesignedSamples,Ground.Rivers,
   [&Ground](const FVector2D& XY){return Ground.At(XY);});
  AutoBridgeBases.Reset();
  for(int32 I=0;I<Knots.Num();++I)
  {
   const int32 Point=Knots[I].X,Station=HandleStations[I];
   const double DeckZ=Result[Station].Z;
   TerrainHandles[Point].Z=DeckZ;
   if(Spans.ContainsByPredicate([Station](FIntPoint Bounds){return Station>Bounds.X && Station<Bounds.Y;}))
    AutoBridgeBases.Add(Point,DeckZ-2.-(Transform.TransformPosition(PointsMeters[Point]*100.).Z-TerrainOriginZ));
  }
 }
 // 先按原始地形识别桥跨，桥面和手工设计坡段不参与地面滤波。
 if(TerrainSmoothingDistance>0.)
 {
  TBitArray<> Fixed(false,Result.Num());
  for(int32 I=0;I<Manual.Num()-1;++I)
   if(Manual[I] || Manual[I+1]) Fixed.SetRange(HandleStations[I],HandleStations[I+1]-HandleStations[I]+1,true);
  for(const FIntPoint& Bridge:Spans) Fixed.SetRange(Bridge.X,Bridge.Y-Bridge.X+1,true);
  int32 First=0;
  for(int32 I=1;I<Result.Num();++I)
   if(Fixed[I] || I==Result.Num()-1)
   {
    SmoothGroundProfile(Result,First,I,TerrainSmoothingDistance*100.);
    First=I;
   }
  for(int32 I=0;I<Knots.Num();++I) TerrainHandles[Knots[I].X].Z=Result[HandleStations[I]].Z;
 }
 if(OutBridgeSpans) *OutBridgeSpans=MoveTemp(Spans);
 return Result;
}
void ALxPolylineRoadActor::SetPointCount(int32 Count) { PointCount=Count;RebuildRoad(); }
void ALxPolylineRoadActor::SetPointPosition(int32 Index,FVector PositionMeters)
{ if(PointsMeters.IsValidIndex(Index) && !PositionMeters.ContainsNaN()) { PointsMeters[Index]=PositionMeters;RebuildRoad(); } }
void ALxPolylineRoadActor::OnConstruction(const FTransform& Transform) {
#if WITH_EDITOR
 EndLiveRoad();
#endif
 Super::OnConstruction(Transform);if(!CanReuseFinalGeometry()) RebuildRoad();
}
void ALxPolylineRoadActor::RebuildRoad() { NormalizeParameters();if(!IsTemplate()) RefreshNetwork(); }
void ALxPolylineRoadActor::ApplyGrassBoxes(const TArray<FBox>& Boxes)
{
 if (!GetWorld() || IsTemplate()) return;
 for (int32 I = GrassOwners.Num()-1; I >= Boxes.Num(); --I)
 {
  ALandscapeProxy::RemoveExclusionBox(GrassOwners[I].Get());
  GrassOwners.Pop();
 }
 for (int32 I = 0; I < Boxes.Num(); ++I)
 {
  if (GrassOwners.IsValidIndex(I))
  {
   if (GrassBoxes.IsValidIndex(I) && GrassBoxes[I] == Boxes[I]) continue;
   ALandscapeProxy::RemoveExclusionBox(GrassOwners[I].Get());
  }
  else GrassOwners.Add(NewObject<ULxRoadGrassRegion>(this, NAME_None, RF_Transient));
  ALandscapeProxy::AddExclusionBox(GrassOwners[I].Get(), Boxes[I]);
 }
 GrassBoxes = Boxes;
}
void ALxPolylineRoadActor::PostRegisterAllComponents()
{
 Super::PostRegisterAllComponents();
 if(bCommittingHandle) return;
 using namespace LxPolylineRoad;
 if (IsTemplate() || !GetWorld() || (!GetWorld()->IsGameWorld() && GetWorld()->WorldType != EWorldType::Editor)) return;
 if(!SavedGrassBoxes.IsEmpty() && SavedGrassTransform.Equals(GetActorTransform()) && CanReuseFinalGeometry())
 {
  TerrainHandles=SavedHandles;
  ApplyGrassBoxes(SavedGrassBoxes);
  return;
 }
 FSource Source;
 Source.Actor = this;
 FGround Ground(GetWorld());
#if WITH_EDITOR
 const bool bLegacyLayout=!bRequestedLayoutMigration && HasAnyFlags(RF_WasLoaded) && SavedGrassBoxes.IsEmpty()
  && RoadMesh && RoadMesh->GetNumSections()>0 && GetWorld()->WorldType==EWorldType::Editor;
#endif
 Source.Path=BuildWorldPath(Ground);
#if WITH_EDITOR
 if(bLegacyLayout)
 {
  bRequestedLayoutMigration=true;
  LxGeneratedMeshBuild::RequestPreview(this);
 }
#endif
 Source.IndexPath();
 if (Source.Path.Num() >= 2 && Footprint(Source.Path, RoadWidth*50., Source.Surface))
 {
  if (bGenerateCurb) PolygonsOffset(CurbWidth*100.,Source.Surface,Source.Expanded,false,4.,EPolygonOffsetJoinType::Miter);
  else Source.Expanded = Source.Surface;
  TArray<FSource> Single={Source};
  MakeSidewalks(Single,{0},Source.Surface,Source.Expanded);
  ApplyGrassBoxes(GrassFootprint(Single[0]));
 }
}
void ALxPolylineRoadActor::PostUnregisterAllComponents()
{
 if(!bCommittingHandle) ApplyGrassBoxes({});
 Super::PostUnregisterAllComponents();
}
void ALxPolylineRoadActor::Destroyed() { RefreshNetwork(true);Super::Destroyed(); }

void ALxPolylineRoadActor::RefreshNetwork(bool bRemoving)
{
 using namespace LxPolylineRoad;
 static bool bRefreshing=false;
 if(bRefreshing || !GetWorld()) return;
 TGuardValue<bool> Guard(bRefreshing,true);
 FGround Ground(GetWorld());
 const TArray<TWeakObjectPtr<ALxPolylineRoadActor>> OldNeighbors=PreviousNeighbors;
 TArray<FSource> Sources;
 TMap<ALxPolylineRoadActor*,FBox2D> Candidates;
 TArray<ALxPolylineRoadActor*> Affected;
 for(TActorIterator<ALxPolylineRoadActor> It(GetWorld());It;++It)
 {
  ALxPolylineRoadActor* A=*It;
  if((bRemoving && A==this) || A->IsActorBeingDestroyed() || A->IsTemplate()) continue;
  // 平滑路径位于控制点包围盒内，先确定可能连通的路段，再查询昂贵的地面高度。
  FBox2D Bounds(ForceInit);
  for(const FVector& P:A->PointsMeters)
   Bounds+=FVector2D(A->GetActorTransform().TransformPosition(P*100.));
  Candidates.Add(A,Bounds.ExpandBy(A->RoadWidth*50.+A->ConnectDistance*100.+1.));
  if(A==this || OldNeighbors.Contains(A)) Affected.Add(A);
 }
 for(int32 I=0;I<Affected.Num();++I)
 {
  ALxPolylineRoadActor* Current=Affected[I];
  if(!Current->bAutoConnect) continue;
  for(const auto& Entry:Candidates)
   if(Entry.Key->bAutoConnect && Candidates[Current].Intersect(Entry.Value))
    Affected.AddUnique(Entry.Key);
 }
 for(ALxPolylineRoadActor* A:Affected)
 {
  A->NormalizeParameters();FSource S;S.Actor=A;
#if WITH_EDITOR
  A->PreviewStations.Reset();
  S.Path=A->BuildWorldPath(Ground,&S.BridgeSpans,&A->PreviewStations);
  A->PreviewBaseline=S.Path;
#else
  S.Path=A->BuildWorldPath(Ground,&S.BridgeSpans);
#endif
  if(S.Path.Num()<2) { A->LampInstances->ApplyLayout({},A->LampSettings.Kind);A->TerrainHandles.Reset();A->SavedHandles.Reset();A->SavedGrassBoxes.Reset();A->BaseTerrainSamples.Reset();A->WalkTerrainSamples.Reset();A->GenerationDiagnostic=TEXT("至少需要两个水平位置不同的控制点；不能用纯竖直线生成道路。");A->MarkGeometryDirty();A->GeometryInputs.Reset();A->ApplyGrassBoxes({});A->RebuildRoadFoundation({});CastChecked<ULxCompactProceduralMeshComponent>(A->RoadMesh)->SetVisualMeshSection(0,FProcMeshSection());CastChecked<ULxCompactProceduralMeshComponent>(A->RoadMesh)->SetVisualMeshSection(1,FProcMeshSection());if(A->RoadMesh->GetNumSections()>2) CastChecked<ULxCompactProceduralMeshComponent>(A->RoadMesh)->SetVisualMeshSection(2,FProcMeshSection());A->SidewalkInputs.Reset();if(!LxGeneratedMeshBuild::IsPreview(A)) A->RoadMesh->ClearCollisionConvexMeshes();A->OptimizedMesh->MarkSourceDirty();A->OptimizedMesh->Synchronize(A->RoadMesh);continue; }
  S.IndexPath();
  for(FVector P:S.Path) S.Bounds+=P;
  if(!Footprint(S.Path,A->RoadWidth*50.,S.Surface)) { A->GenerationDiagnostic=TEXT("道路轮廓计算失败，请检查重复点和极端坐标。");A->ReportBuildFailure();continue; }
  Sources.Add(MoveTemp(S));
 }
 Sources.Sort([](const FSource& A,const FSource& B){return A.Actor->GetPathName()<B.Actor->GetPathName();});
 TArray<TArray<int32>> Links;Links.SetNum(Sources.Num());
 for(int32 I=0;I<Sources.Num();++I) for(int32 J=I+1;J<Sources.Num();++J)
 {
  FSource& A=Sources[I];FSource& B=Sources[J];if(!A.Actor->bAutoConnect || !B.Actor->bAutoConnect) continue;
  const double Reach=(A.Actor->RoadWidth+B.Actor->RoadWidth)*50.+FMath::Min(A.Actor->ConnectDistance,B.Actor->ConnectDistance)*100.;
  if(!A.Bounds.ExpandBy(FVector(Reach,Reach,FMath::Min(A.Actor->ConnectHeight,B.Actor->ConnectHeight)*100.+.01)).Intersect(B.Bounds)) continue;
  const bool bJoin=Compatible(A,B) || Bridge(A,B,false) || Bridge(B,A,false);
  if(!bJoin) continue;
  Links[I].Add(J);Links[J].Add(I);Bridge(A,B,true);Bridge(B,A,true);
 }
 TSet<int32> Visited;
 for(int32 Start=0;Start<Sources.Num();++Start)
 {
  if(Visited.Contains(Start)) continue;
  TArray<int32> Group={Start};Visited.Add(Start);
  for(int32 K=0;K<Group.Num();++K) for(int32 Next:Links[Group[K]])
  { if(!Visited.Contains(Next)) { Visited.Add(Next);Group.Add(Next); } }
  Group.Sort();bool bAffected=false;
  for(int32 Index:Group) if(Sources[Index].Actor==this || OldNeighbors.Contains(Sources[Index].Actor)) bAffected=true;
  if(!bAffected) continue;
  TArray<FGeneralPolygon2d> All,Union,AllExpanded,UnionExpanded;
  bool bGroupSuccess=RoundJunctions(Sources,Group);
  for(int32 Index:Group)
  {
   FSource& S=Sources[Index];TArray<FGeneralPolygon2d> Merged;
   bGroupSuccess &= PolygonsUnion(S.Surface,Merged,false);S.Surface=MoveTemp(Merged);All.Append(S.Surface);
   if(S.Actor->bGenerateCurb)
   { bGroupSuccess &= PolygonsOffset(S.Actor->CurbWidth*100.,S.Surface,S.Expanded,false,4.,EPolygonOffsetJoinType::Miter); }
   else S.Expanded=S.Surface;
   AllExpanded.Append(S.Expanded);
  }
  bGroupSuccess &= PolygonsUnion(All,Union,false);bGroupSuccess &= PolygonsUnion(AllExpanded,UnionExpanded,false);
  bGroupSuccess &= MakeSidewalks(Sources,Group,Union,UnionExpanded);
  TArray<uint8> WalkInputs;
  FMemoryWriter WalkWriter(WalkInputs);
  TArray<FGeneralPolygon2d> WalkBoundary,AllWalk;
  for(int32 Index:Group)
  {
   const FSource& S=Sources[Index];AllWalk.Append(S.Walk);
   float Left=S.Actor->Sidewalk.WidthCm(false),Right=S.Actor->Sidewalk.WidthCm(true);
   WalkWriter<<Left<<Right;
  }
  if(!AllWalk.IsEmpty()) bGroupSuccess &= PolygonsUnion(AllWalk,WalkBoundary,false);
  TArray<FGeneralPolygon2d> Prior,PriorExpanded;
  for(int32 Index:Group)
  {
   bool bSuccess=bGroupSuccess;
   FSource& S=Sources[Index];ALxPolylineRoadActor* A=S.Actor;
   TArray<uint8> Inputs;FMemoryWriter Writer(Inputs);
   for(int32 Member:Group)
   { FString Identity=Sources[Member].Actor->GetPathName();Writer<<Identity;
    // 只采集道路自身参数，堤身尺寸或材质变化不会重写路面顶点。
    ALxPolylineRoadActor* RoadActor=Sources[Member].Actor;
    FTransform Transform=RoadActor->GetActorTransform();Writer<<Transform;
    if(RoadActor->bFollowTerrain) Writer<<Sources[Member].Path<<Sources[Member].BridgeSpans;
    for(TFieldIterator<FProperty> It(ALxPolylineRoadActor::StaticClass(),EFieldIteratorFlags::ExcludeSuper);It;++It)
    {
     if(!It->HasAnyPropertyFlags(CPF_Edit) || It->HasAnyPropertyFlags(CPF_EditConst|CPF_Transient)
      || It->GetFName()==GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,Sidewalk)
      || It->GetFName()==GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,LampSettings)
      || It->GetFName()==GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,SidewalkMaterial)
      || It->GetFName()==GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,RoadMaterial)
      || It->GetFName()==GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,CurbMaterial)) continue;
     FString Value;It->ExportTextItem_Direct(Value,It->ContainerPtrToValuePtr<void>(RoadActor),nullptr,RoadActor,PPF_None);Writer<<Value;
    } }
   const int64 PreviewOffset=Writer.Tell();bool bPreview=LxGeneratedMeshBuild::IsPreview(A);Writer<<bPreview;
   A->PreviousNeighbors.Reset();for(int32 Member:Group) if(Member!=Index) A->PreviousNeighbors.Add(Sources[Member].Actor);

   A->RebuildRoadFoundation(S.Path);
   A->RoadMesh->SetMaterial(0,A->RoadMaterial);A->RoadMesh->SetMaterial(1,A->CurbMaterial);
   A->OptimizedMesh->SetMaterial(0,A->RoadMaterial);A->OptimizedMesh->SetMaterial(1,A->CurbMaterial);
   UMaterialInterface* WalkMaterial=A->SidewalkMaterial ? A->SidewalkMaterial.Get() : A->RoadMaterial.Get();
   if(!S.Walk.IsEmpty() || A->RoadMesh->GetNumSections()>2)
   {
    A->RoadMesh->SetMaterial(2,WalkMaterial);A->OptimizedMesh->SetMaterial(2,WalkMaterial);
   }
   // 正式网格进入预览时，若只有堤身变化则保留道路顶点及原碰撞源。
   const bool bSamePreviewGeometry=bPreview && A->GeometryInputs.Num()==Inputs.Num() && PreviewOffset>0
    && FMemory::Memcmp(A->GeometryInputs.GetData(),Inputs.GetData(),PreviewOffset)==0;
   const bool bSameInputs=A->GeometryInputs==Inputs || bSamePreviewGeometry;
   const bool bTerrainBaseValid=bSameInputs && (!A->bFollowTerrain || (!A->BaseTerrainSamples.IsEmpty() && Ground.Unchanged(A->BaseTerrainSamples)));
   const bool bReuseRoad=bTerrainBaseValid && !Inputs.IsEmpty();
   const bool bWalkGroundValid=bReuseRoad && (!A->bFollowTerrain || Ground.Unchanged(A->WalkTerrainSamples));
   if(bSuccess && bReuseRoad && bWalkGroundValid && A->SidewalkInputs==WalkInputs) {
    if(!bPreview && A->SavedGrassBoxes.IsEmpty())
    {
     A->ApplyGrassBoxes(GrassFootprint(S));
     A->SavedGrassBoxes=A->GrassBoxes; A->SavedHandles=A->TerrainHandles; A->SavedGrassTransform=A->GetActorTransform();
    }
    UpdateLamps(S,Sources,Group);A->OptimizedMesh->AcceptUnchangedSource();
    Prior.Append(S.Surface);PriorExpanded.Append(S.Expanded);continue;
   }
   // 邻路输入变化也必须先进入预览，再决定是否生成碰撞，避免编辑时烹饪正式凸包。
   A->MarkGeometryDirty();bPreview=LxGeneratedMeshBuild::IsPreview(A);Writer.Seek(PreviewOffset);Writer<<bPreview;
   TArray<FGeneralPolygon2d> Surface,Curbs,Outside;
   const FOutlineIndex RoadOutline(Union);
   FMesh Road,Curb,Walk;Curb.CurbOutline=&RoadOutline;TArray<TArray<FVector>> Hulls;
   const bool bCollision=A->bEnableCollision && !bPreview;
   const bool bBuildBase=!bReuseRoad || !bPreview;
   TMap<FVector2D,double> BaseFootings,WalkFootings;
   TArray<FGeneralPolygon2d> Openings;
   const double OuterWidth=A->RoadWidth*50.+(A->bGenerateCurb ? A->CurbWidth*100. : 0.)+
    FMath::Max(A->Sidewalk.WidthCm(false),A->Sidewalk.WidthCm(true))+100.;
   for(const FIntPoint& Span:S.BridgeSpans)
   {
    TArray<FVector> Axis(S.Path.GetData()+Span.X,Span.Y-Span.X+1);
    TArray<FGeneralPolygon2d> Part;
    bSuccess &= Footprint(Axis,OuterWidth,Part);
    Openings.Append(MoveTemp(Part));
   }
   // 按两头桥台裁开各材质分区，跨内只挤出桥面厚度，陆侧独立生成接地实体。
   const auto BuildSection=[&](const TArray<FGeneralPolygon2d>& Polys,const TArray<FGeneralPolygon2d>& Boundary,
    double Top,FMesh& Mesh,TMap<FVector2D,double>& Footings,bool bWalk=false)
   {
    const double Bottom=-A->RoadDepth*100.;
    if(Openings.IsEmpty() || Polys.IsEmpty())
     return Extrude(Polys,Boundary,Sources,Group,*A,Top,Bottom,Mesh,Hulls,bCollision,Ground,Footings,Openings,false,bWalk);
    TArray<FGeneralPolygon2d> Land,Deck;
    return PolygonsDifference(Polys,Openings,Land) && PolygonsIntersection(Polys,Openings,Deck) &&
     Extrude(Land,Boundary,Sources,Group,*A,Top,Bottom,Mesh,Hulls,bCollision,Ground,Footings,Openings,false,bWalk) &&
     Extrude(Deck,Boundary,Sources,Group,*A,Top,Bottom,Mesh,Hulls,bCollision,Ground,Footings,Openings,true,bWalk);
   };
   if(bBuildBase)
   {
    bSuccess &= PolygonsDifference(S.Surface,Prior,Surface);
    bSuccess &= PolygonsDifference(S.Expanded,Union,Outside);
    bSuccess &= PolygonsDifference(Outside,PriorExpanded,Curbs);OpenEnds(S,Curbs);
    bSuccess &= BuildSection(Surface,Union,0.,Road,BaseFootings);
    if(A->bGenerateCurb) bSuccess &= BuildSection(Curbs,Curbs,A->CurbHeight*100.,Curb,BaseFootings);
   }
   bSuccess &= BuildSection(S.Walk,WalkBoundary,0.,Walk,WalkFootings,true);
   if(!bSuccess) { A->GenerationDiagnostic=TEXT("道路并集或三角化失败，保留上次网格，请检查控制点。");A->ReportBuildFailure();
    // 保留旧网格的路段仍占用其轮廓，后续道路不得覆盖它。
    Prior.Append(S.Surface);PriorExpanded.Append(S.Expanded);continue; }
   A->ApplyGrassBoxes(GrassFootprint(S));
   if(!bPreview)
   {
    A->SavedGrassBoxes=A->GrassBoxes;
    A->SavedHandles=A->TerrainHandles;
    A->SavedGrassTransform=A->GetActorTransform();
   }
   UpdateLamps(S,Sources,Group);
   if(bBuildBase) A->BaseTerrainSamples=MoveTemp(BaseFootings);
   A->WalkTerrainSamples=MoveTemp(WalkFootings);
   A->SidewalkInputs=WalkInputs;A->GeometryInputs=MoveTemp(Inputs);A->GenerationDiagnostic.Reset();
   A->OptimizedMesh->MarkSourceDirty();
   if(bBuildBase) { Road.Submit(A->RoadMesh,0,A->RoadMaterial);Curb.Submit(A->RoadMesh,1,A->CurbMaterial); }
   if(!S.Walk.IsEmpty() || A->RoadMesh->GetNumSections()>2) Walk.Submit(A->RoadMesh,2,WalkMaterial);
   A->RoadMesh->SetCollisionEnabled(bCollision?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
   // 预览仅暂停已有碰撞，避免每次拖动重复烹饪空碰撞体；正式阶段再替换完整凸包。
   if(!bPreview) A->RoadMesh->SetCollisionConvexMeshes(Hulls);
   A->OptimizedMesh->bEnableNanite=A->bEnableNanite;A->OptimizedMesh->Synchronize(A->RoadMesh);
   Prior.Append(S.Surface);PriorExpanded.Append(S.Expanded);
  }
 }
}
#if WITH_EDITOR
/** 交换控制点及地形设计基准，由道路的撤销回调恢复连接和显示。 */
class FLxTerrainHandleChange final : public FSwapChange
{
 /** 被拖动的控制点。 */
 int32 Index;
 /** 待恢复的局部米制位置。 */
 TArray<FVector> Positions;
 /** 恢复抬高道路及桥跨时需要的原始地面高度。 */
 TMap<int32,double> Locked,Bridges;
public:
 /** 仅记录编辑输入，不复制生成组件。 */
 FLxTerrainHandleChange(const ALxPolylineRoadActor& Road,int32 InIndex)
  :Index(InIndex),Positions(Road.PointsMeters),Locked(Road.LockedGroundHeights),Bridges(Road.AutoBridgeBases) {}
 /** 恢复输入，同时捕获反向操作。 */
 TUniquePtr<FChange> Execute(UObject* Object) override
 {
  auto* Road=CastChecked<ALxPolylineRoadActor>(Object);
  auto Reverse=Road->CaptureTerrainHandleChange(Index);
  Road->PointsMeters=Positions;
  Road->PointCount=Positions.Num();
  Road->LockedGroundHeights=Locked;
  Road->AutoBridgeBases=Bridges;
  Road->MarkGeometryDirty();
  return Reverse;
 }
 /** 在事务列表中标记道路控制点编辑。 */
 FString ToString() const override { return TEXT("移动贴地道路控制点"); }
};
TUniquePtr<FChange> ALxPolylineRoadActor::CaptureTerrainHandleChange(int32 Index) const
{ return MakeUnique<FLxTerrainHandleChange>(*this,Index); }
void ALxPolylineRoadActor::EndLiveRoad()
{
 if(LiveSections.IsEmpty()) return;
 OptimizedMesh->RestoreMeshVisibility();
 RoadMesh->PushEditorVisibilityToProxy(RoadMesh->GetHiddenEditorViews());
 OptimizedMesh->PushEditorVisibilityToProxy(OptimizedMesh->GetHiddenEditorViews());
 for(auto& Weak:LiveSections) if(auto* Mesh=Weak.Get()) Mesh->DestroyComponent();
 LiveSections.Reset();
 LivePaths.Reset();
}
void ALxPolylineRoadActor::UpdateLiveRoad(const FVector* HoverMeters,int32 ChangedPoint)
{
 using namespace LxPolylineRoad;
 if(!bFollowTerrain || !GetWorld() || GetWorld()->IsGameWorld() || IsTemplate()) return;
 const int32 Total=PointsMeters.Num()+(HoverMeters?1:0);
 const int32 Point=HoverMeters ? Total-1 : ChangedPoint;
 // 点两侧的圆角可能改变相邻段。两端额外读入控制点，用于转角和坡度切线。
 if(LiveSections.IsEmpty() && Point>=0 && PreviewStations.Num()>=2 &&
    (PreviewStations.Num()==Total || (Point==Total-1 && PreviewStations.Num()==Total-1)))
  SubmitLiveSpans(PreviewBaseline,PreviewStations,0,PreviewStations.Num()-1,0,PreviewStations.Num()-2);
 const bool bLocal=Point>=0 && Point<Total && LivePaths.Num()>0 &&
  (LivePaths.Num()==Total-1 || (Point==Total-1 && LivePaths.Num()==Total-2));
 int32 FirstSpan=bLocal?FMath::Max(0,Point-2):0;
 int32 LastSpan=bLocal?FMath::Min(Total-2,Point+1):Total-2;
 const int32 Offset=FMath::Max(0,FirstSpan-2);
 const int32 Limit=FMath::Min(Total-1,LastSpan+3);
 TArray<int32> Stations;
 TArray<FVector> ConfirmedHandles;
 if(HoverMeters || bLocal) ConfirmedHandles=TerrainHandles;
 TArray<FVector> Path;
 {
  // 游标落点与预览中的桥跨基准只参与此次求解。
  TGuardValue<TArray<FVector>> Controls(PointsMeters,PointsMeters);
  TGuardValue<TMap<int32,double>> Locks(LockedGroundHeights,LockedGroundHeights);
  TGuardValue<TMap<int32,double>> Bridges(AutoBridgeBases,AutoBridgeBases);
  TGuardValue<double> Origin(TerrainOriginZ,TerrainOriginZ);
  if(HoverMeters) PointsMeters.Add(*HoverMeters);
  if(bLocal)
  {
   PointsMeters.SetNum(Limit+1);PointsMeters.RemoveAt(0,Offset);
   LockedGroundHeights.Reset();AutoBridgeBases.Reset();
   for(int32 I=Offset;I<=Limit;++I)
   {
    if(const double* Z=Locks.GetOriginalValue().Find(I)) LockedGroundHeights.Add(I-Offset,*Z);
    if(const double* Z=Bridges.GetOriginalValue().Find(I)) AutoBridgeBases.Add(I-Offset,*Z);
   }
  }
  FGround Ground(GetWorld());
  Path=BuildWorldPath(Ground,nullptr,&Stations);
  if(bLocal && !HoverMeters && Stations.Num()==Limit-Offset+1)
  {
   ConfirmedHandles.SetNum(Total);
   for(int32 I=FirstSpan;I<=LastSpan+1;++I) ConfirmedHandles[I]=TerrainHandles[I-Offset];
  }
  if(HoverMeters || bLocal) TerrainHandles=MoveTemp(ConfirmedHandles);
 }
 // 重合控制点会改变有效段编号，此时按完整拓扑重新建立预览。
 if(bLocal && Stations.Num()!=Limit-Offset+1)
 {
  EndLiveRoad();
  PreviewStations.Reset();
  UpdateLiveRoad(HoverMeters);
  return;
 }
 const int32 Count=bLocal?Total-1:FMath::Max(0,Stations.Num()-1);
 LastSpan=FMath::Min(LastSpan,Count-1);
 // 锁定窗口外缘的横截面与切线，避免局部桥跨或滤波窗口和缓存段间出现裂缝。
 if(bLocal && FirstSpan>0)
 {
  const auto& Left=LivePaths[FirstSpan-1];
  const int32 I=Stations[FirstSpan-Offset];
  if(Left.Num()>=3 && I>0 && I+1<Path.Num())
  { Path[I-1]=Left[Left.Num()-3];Path[I]=Left[Left.Num()-2];Path[I+1]=Left.Last(); }
 }
 if(bLocal && LastSpan+1<LivePaths.Num())
 {
  const auto& Right=LivePaths[LastSpan+1];
  const int32 I=Stations[LastSpan+1-Offset];
  if(Right.Num()>=3 && I>0 && I+1<Path.Num())
  { Path[I-1]=Right[0];Path[I]=Right[1];Path[I+1]=Right[2]; }
 }
 SubmitLiveSpans(Path,Stations,Offset,Count,FirstSpan,LastSpan);
}

void ALxPolylineRoadActor::SubmitLiveSpans(const TArray<FVector>& Path,const TArray<int32>& Stations,int32 Offset,int32 Count,int32 FirstSpan,int32 LastSpan)
{
 using namespace LxPolylineRoad;
 while(LiveSections.Num()>Count)
 {
  if(auto* Mesh=LiveSections.Pop().Get()) Mesh->DestroyComponent();
 }
 LiveSections.SetNum(Count);LivePaths.SetNum(Count);
 if(!Count)
 {
  RoadMesh->PushEditorVisibilityToProxy(RoadMesh->GetHiddenEditorViews());
  OptimizedMesh->PushEditorVisibilityToProxy(OptimizedMesh->GetHiddenEditorViews());
  return;
 }
 const FTransform Transform=GetActorTransform();
 const double Half=RoadWidth*50.,Curb=bGenerateCurb?CurbWidth*100.:0.;
 const double Left=Sidewalk.WidthCm(false),Right=Sidewalk.WidthCm(true);
 for(int32 Span=FirstSpan;Span<=LastSpan;++Span)
 {
  const int32 First=Stations[Span-Offset],Last=Stations[Span-Offset+1];
  TArray<FVector> Samples;
  Samples.Add(Path[FMath::Max(0,First-1)]);
  Samples.Append(Path.GetData()+First,Last-First+1);
  Samples.Add(Path[FMath::Min(Last+1,Path.Num()-1)]);
  auto* Mesh=LiveSections[Span].Get();
  if(Mesh && LivePaths[Span]==Samples) continue;
  if(!Mesh)
  {
   Mesh=NewObject<ULxCompactProceduralMeshComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient|RF_TextExportTransient);
   Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   Mesh->SetCanEverAffectNavigation(false);
   Mesh->SetHiddenInGame(true);
   Mesh->SetupAttachment(GetRootComponent());
   Mesh->RegisterComponent();
   LiveSections[Span]=Mesh;
  }
  LivePaths[Span]=MoveTemp(Samples);
  FMesh Surface,Edges,Walk;
  FVector Previous[6];
  for(int32 I=First;I<=Last;++I)
  {
   const FVector Before=(Path[I]-Path[FMath::Max(0,I-1)]).GetSafeNormal2D();
   const FVector After=(Path[FMath::Min(I+1,Path.Num()-1)]-Path[I]).GetSafeNormal2D();
   FVector Axis=(Before+After).GetSafeNormal2D();
   if(Axis.IsNearlyZero()) Axis=After;
   const FVector Normal=FVector(-Axis.Y,Axis.X,0.)/FMath::Max(.25,FVector::DotProduct(Axis,After.IsNearlyZero()?Before:After));
   const double Offsets[]={-Half-Curb-Left,-Half-Curb,-Half,Half,Half+Curb,Half+Curb+Right};
   FVector Row[6];
   for(int32 K=0;K<6;++K) Row[K]=Path[I]+Normal*Offsets[K];
   if(I>First)
   {
    const auto Strip=[&](int32 K,double Lift,FMesh& Out)
    {
     const FVector Z(0,0,Lift);
     Out.Triangle(Previous[K]+Z,Row[K]+Z,Row[K+1]+Z,FVector::UpVector,Transform);
     Out.Triangle(Previous[K]+Z,Row[K+1]+Z,Previous[K+1]+Z,FVector::UpVector,Transform);
    };
    Strip(2,0.,Surface);
    const double Lift=CurbHeight*100.;
    if(Curb>0.) { Strip(1,Lift,Edges);Strip(3,Lift,Edges); }
    if(Left>0.) Strip(0,Lift,Walk);
    if(Right>0.) Strip(4,Lift,Walk);
   }
   for(int32 K=0;K<6;++K) Previous[K]=Row[K];
  }
  Surface.Submit(Mesh,0,RoadMaterial);
  if(!Edges.V.IsEmpty()) Edges.Submit(Mesh,1,CurbMaterial);
  if(!Walk.V.IsEmpty()) Walk.Submit(Mesh,2,SidewalkMaterial?SidewalkMaterial.Get():RoadMaterial.Get());
 }
 // 只有全部路段已提交有效路面时才由拖动预览接替原路面。
 const bool bReady = !LiveSections.ContainsByPredicate([](const auto& Weak)
 {
  auto* Mesh = Weak.Get();
  const auto* Section = Mesh && Mesh->IsRegistered() ? Mesh->GetProcMeshSection(0) : nullptr;
  return !Section || !Section->bSectionVisible || Section->ProcIndexBuffer.Num() < 3;
 });
 if (!bReady) OptimizedMesh->RestoreMeshVisibility();
 for (const auto& Weak : LiveSections)
  if (auto* Mesh = Weak.Get()) Mesh->SetVisibility(bReady);
 RoadMesh->PushEditorVisibilityToProxy(bReady ? MAX_uint64 : RoadMesh->GetHiddenEditorViews());
 OptimizedMesh->PushEditorVisibilityToProxy(bReady ? MAX_uint64 : OptimizedMesh->GetHiddenEditorViews());
}
void ALxPolylineRoadActor::CommitTerrainHandle()
{
 EndLiveRoad();
 TGuardValue<bool> Guard(bCommittingHandle,true);
 auto* Property=FindFProperty<FProperty>(GetClass(),GET_MEMBER_NAME_CHECKED(ALxPolylineRoadActor,PointsMeters));
 FPropertyChangedEvent Event(Property,EPropertyChangeType::ValueSet);
 PostEditChangeProperty(Event);
}
void ALxPolylineRoadActor::MoveTerrainHandle(int32 Index,const FVector& PositionMeters)
{
 const FVector Previous=PointsMeters[Index];
 PointsMeters[Index]=PositionMeters;
 NormalizeParameters();
 if(TerrainHandles.IsValidIndex(Index))
  TerrainHandles[Index]+=GetActorTransform().TransformVector((PointsMeters[Index]-Previous)*100.);
}
void ALxPolylineRoadActor::FinishTerrainPlacement()
{
 if(!bFollowTerrain || IsTemplate()) return;
 TerrainOriginZ=LxPolylineRoad::FGround::Missing;
 LockedGroundHeights.Reset();
 AutoBridgeBases.Reset();
 LxGeneratedMeshBuild::RequestPreview(this);
}
void ALxPolylineRoadActor::PreEditChange(FProperty* Property)
{ if(!IsTemplate()) { UObject::PreEditChange(Property);return; }Super::PreEditChange(Property); }
void ALxPolylineRoadActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
 NormalizeParameters();LxGeneratedMeshBuild::RequestPreview(this);
 if(!IsTemplate() && (Event.ChangeType&EPropertyChangeType::Interactive)!=0) { UObject::PostEditChangeProperty(Event);return; }
 Super::PostEditChangeProperty(Event);
}
void ALxPolylineRoadActor::PostEditMove(bool bFinished)
{ LxGeneratedMeshBuild::RequestPreview(this);if(bFinished) Super::PostEditMove(true); }
void ALxPolylineRoadActor::PostEditUndo() { Super::PostEditUndo();RebuildRoad(); }
#endif
