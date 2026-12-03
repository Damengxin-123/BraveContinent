#include "LxPolylineSeawallActor.h"
#include "LxAssembly/GeneratedMesh/LxCompactProceduralMeshComponent.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshRenderComponent.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshBuild.h"
#include "Serialization/MemoryWriter.h"

namespace LxPolylineSeawall
{
 /** 统一有限值和两位小数。 */
 float Value(float Input,float Min,float Max)
 { return FMath::IsFinite(Input)?FMath::RoundToFloat(FMath::Clamp(Input,Min,Max)*100.f)/100.f:Min; }
 /** 硬边石面分区，UV 为沿堤和沿坡的真实米制距离。 */
 struct FSurface
 {
  /** 复用组件需要的可见几何描述。 */
  FProcMeshSection Section;
  /** 按外侧方向修正绕序，并由 UV 求得正确的法线切线基。 */
  void Triangle(FVector A,FVector B,FVector C,FVector2D UA,FVector2D UB,FVector2D UC,
   float WA,float WB,float WC,FVector Out,const FTransform& Transform)
  {
   if(FVector::DotProduct(FVector::CrossProduct(C-A,B-A),Out)<0) { Swap(B,C);Swap(UB,UC);Swap(WB,WC); }
   A=Transform.InverseTransformPosition(A);B=Transform.InverseTransformPosition(B);C=Transform.InverseTransformPosition(C);
   const FVector N=FVector::CrossProduct(C-A,B-A).GetSafeNormal();if(N.IsNearlyZero()) return;
   const FVector2D DU=UB-UA,DV=UC-UA;const double Det=DU.X*DV.Y-DU.Y*DV.X;
   FVector T=FMath::Abs(Det)>.000001?((B-A)*DV.Y-(C-A)*DU.Y)/Det:B-A;
   const FVector Bitangent=FMath::Abs(Det)>.000001?((C-A)*DU.X-(B-A)*DV.X)/Det:C-A;
   T=(T-N*FVector::DotProduct(N,T)).GetSafeNormal();
   const FProcMeshTangent Tangent(T,FVector::DotProduct(FVector::CrossProduct(N,T),Bitangent)<0);
   const FVector Points[]={A,B,C};const FVector2D UVs[]={UA,UB,UC};const float Wet[]={WA,WB,WC};
   const int32 Base=Section.ProcVertexBuffer.Num();
   for(int32 K=0;K<3;++K)
   {
    FProcMeshVertex V;V.Position=Points[K];V.Normal=N;V.Tangent=Tangent;V.UV0=UVs[K];
    V.Color=FColor(uint8(FMath::Clamp(Wet[K],0.f,1.f)*255.f),255,255,255);
    Section.ProcVertexBuffer.Add(V);Section.SectionLocalBox+=V.Position;
   }
   Section.ProcIndexBuffer.Append({uint32(Base),uint32(Base+1),uint32(Base+2)});
  }
  /** 共面四边形保留独立面法线。 */
  void Quad(FVector A,FVector B,FVector C,FVector D,FVector2D UA,FVector2D UB,FVector2D UC,FVector2D UD,
   float WA,float WB,float WC,float WD,FVector Out,const FTransform& Transform)
  { Triangle(A,B,C,UA,UB,UC,WA,WB,WC,Out,Transform);Triangle(A,C,D,UA,UC,UD,WA,WC,WD,Out,Transform); }
 };
}

ALxPolylineSeawallActor::ALxPolylineSeawallActor()
{
 PointCount=4;PointsMeters={{0,0,0},{24,0,0},{44,12,0},{68,12,0}};
 WallMesh=CreateDefaultSubobject<ULxCompactProceduralMeshComponent>(TEXT("SeawallMesh"));WallMesh->SetupAttachment(RoadMesh);
 WallMesh->bUseComplexAsSimpleCollision=false;WallMesh->SetCollisionProfileName(TEXT("BlockAll"));WallMesh->SetGenerateOverlapEvents(false);
 WallOptimizedMesh=CreateDefaultSubobject<ULxGeneratedMeshRenderComponent>(TEXT("SeawallOptimizedMesh"));WallOptimizedMesh->SetupAttachment(WallMesh);
}

void ALxPolylineSeawallActor::NormalizeParameters()
{
 Super::NormalizeParameters();using namespace LxPolylineSeawall;
 WallHeight=FMath::Max(Value(WallHeight,.30f,50.f),RoadDepth+.10f);
 SeaSlopeAngle=Value(SeaSlopeAngle,20.f,85.f);LandBatterAngle=Value(LandBatterAngle,0.f,15.f);WetBandHeight=Value(WetBandHeight,0.f,10.f);
}
void ALxPolylineSeawallActor::RebuildSeawall() { RebuildRoad(); }

void ALxPolylineSeawallActor::RebuildRoadFoundation(const TArray<FVector>& WorldPath)
{
 using namespace LxPolylineSeawall;
 WallMesh->SetMaterial(0,LandBrickMaterial);WallMesh->SetMaterial(1,SeaStoneMaterial);
 WallOptimizedMesh->SetMaterial(0,LandBrickMaterial);WallOptimizedMesh->SetMaterial(1,SeaStoneMaterial);
 TArray<uint8> Inputs;FMemoryWriter Writer(Inputs);
 // 堤身不依赖相邻道路和路口圆角，避免连接编辑重复更新整座长堤。
 TArray<FVector> Path=WorldPath;FTransform Transform=GetActorTransform();
 Writer<<Path<<Transform<<RoadWidth<<RoadDepth<<bGenerateCurb<<CurbWidth<<WallHeight<<SeaSlopeAngle<<LandBatterAngle<<bSeaOnLeft<<WetBandHeight<<bEnableCollision;
 const int64 StateOffset=Writer.Tell();bool bPreview=LxGeneratedMeshBuild::IsPreview(this);Writer<<bPreview;
 const bool bSamePreviewGeometry=bPreview && WallGeometryInputs.Num()==Inputs.Num() && StateOffset>0
  && FMemory::Memcmp(WallGeometryInputs.GetData(),Inputs.GetData(),StateOffset)==0;
 if(WallGeometryInputs==Inputs || bSamePreviewGeometry) { WallOptimizedMesh->AcceptUnchangedSource();return; }
 MarkGeometryDirty();bPreview=LxGeneratedMeshBuild::IsPreview(this);Writer.Seek(StateOffset);Writer<<bPreview;
 /** 清理无效源，不保留与当前道路不符的旧堤身；正式保存继续报告失败。 */
 const auto Fail=[&](const TCHAR* Message)
 {
  SeawallDiagnostic=Message;GeneratedLength=0;WallGeometryInputs.Reset();
  auto* Mesh=CastChecked<ULxCompactProceduralMeshComponent>(WallMesh);
  Mesh->SetVisualMeshSection(0,FProcMeshSection());Mesh->SetVisualMeshSection(1,FProcMeshSection());
  if(!bPreview) WallMesh->ClearCollisionConvexMeshes();
  WallMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);WallOptimizedMesh->MarkSourceDirty();WallOptimizedMesh->Synchronize(WallMesh);
  if(*Message) ReportBuildFailure();
 };
 if(Path.Num()<2) { Fail(TEXT("至少需要两个水平位置不同的控制点。"));return; }
 const double Depth=RoadDepth*100.,Height=WallHeight*100.,H=Height-Depth;
 const double SeaRun=H/FMath::Tan(FMath::DegreesToRadians(SeaSlopeAngle));
 const double LandRun=H*FMath::Tan(FMath::DegreesToRadians(LandBatterAngle));
 const double Half=RoadWidth*50.+(bGenerateCurb?CurbWidth*100.:0.);
 const double Sign=bSeaOnLeft?-1.:1.;
 TArray<FVector> Miters;TArray<double> Distances;Distances.Add(0.);
 for(int32 I=0;I<Path.Num();++I)
 {
  const FVector Before=(Path[I]-Path[FMath::Max(0,I-1)]).GetSafeNormal2D();
  const FVector After=(Path[FMath::Min(Path.Num()-1,I+1)]-Path[I]).GetSafeNormal2D();
  const FVector D=I==0?After:I==Path.Num()-1?Before:(Before+After).GetSafeNormal2D();
  const FVector Right(-D.Y,D.X,0);const FVector Segment=I==0?After:Before;
  const double Denom=FVector::DotProduct(Right,FVector(-Segment.Y,Segment.X,0));
  if(Denom<.25) { Fail(TEXT("海堤折返过急，请展开折线或分开建立两段海堤。"));return; }
  Miters.Add(Right/Denom);
  if(I>0) Distances.Add(Distances.Last()+FVector::Dist2D(Path[I-1],Path[I]));
 }
 /** 共享斜接截面使相邻堤段在折点严格贴合，控制点标高始终为路面。 */
 const auto Profile=[&](int32 I)
 {
  const FVector P=Path[I],R=Miters[I]*Sign;
  return TArray<FVector>{P-R*Half-FVector(0,0,Depth),P+R*Half-FVector(0,0,Depth),
   P+R*(Half+SeaRun)-FVector(0,0,Height),P-R*(Half+LandRun)-FVector(0,0,Height)};
 };
 for(int32 I=1;I<Path.Num();++I)
 {
  const auto A=Profile(I-1),B=Profile(I);const FVector Travel=Path[I]-Path[I-1];
  for(int32 K=0;K<4;++K)
   if(FVector::DotProduct((B[K]-A[K])*FVector(1,1,0),Travel)<=.01)
   { Fail(TEXT("转角内侧坡脚发生折叠，请延长相邻线段、减小堤高或增大海侧坡角。"));return; }
 }
 if(Distances.Last()>1000000.) { Fail(TEXT("单座海堤最长为10000.00米，请分段建立并连接顶部道路。"));return; }
 FSurface Land,Sea;TArray<TArray<FVector>> Hulls;
 const bool bCollision=bEnableCollision&&!bPreview;
 /** 潮湿带以坡脚为基准，整条海堤的相同截面高度保持一致。 */
 const auto Wet=[&](double Fraction)->float
 { return WetBandHeight>.0f?float(FMath::Clamp(1.-H*(1.-Fraction)/(WetBandHeight*100.),0.,1.)):0.f; };
 for(int32 I=1;I<Path.Num();++I)
 {
  const auto A=Profile(I-1),B=Profile(I);
  const FVector R=(Miters[I-1]+Miters[I]).GetSafeNormal()*Sign;
  if(bCollision)
  {
   TArray<FVector> Hull;for(FVector P:A) Hull.Add(Transform.InverseTransformPosition(P));
   for(FVector P:B) Hull.Add(Transform.InverseTransformPosition(P));Hulls.Add(MoveTemp(Hull));
  }
  const int32 Steps=FMath::Clamp(FMath::CeilToInt((Distances[I]-Distances[I-1])/200.),1,5000);
  for(int32 S=0;S<Steps;++S)
  {
   const double T0=double(S)/Steps,T1=double(S+1)/Steps;
   const double U0=FMath::Lerp(Distances[I-1],Distances[I],T0)/100.,U1=FMath::Lerp(Distances[I-1],Distances[I],T1)/100.;
   for(int32 K=0;K<4;++K)
   {
    const int32 Next=(K+1)%4;const bool bSide=K==1||K==3;const int32 Rows=bSide?10:1;
    const FVector Out=K==0?FVector::UpVector:K==2?-FVector::UpVector:K==1?R:-R;
    FSurface& Surface=K==1?Sea:Land;
    for(int32 Row=0;Row<Rows;++Row)
    {
     const double V0=double(Row)/Rows,V1=double(Row+1)/Rows;
     const FVector P=FMath::Lerp(A[K],B[K],T0),Q=FMath::Lerp(A[K],B[K],T1);
     const FVector X=FMath::Lerp(A[Next],B[Next],T0),Y=FMath::Lerp(A[Next],B[Next],T1);
     const double L=FVector::Distance(P,X)/100.;
     const float W0=bSide?Wet(K==1?V0:1.-V0):0.f,W1=bSide?Wet(K==1?V1:1.-V1):0.f;
     Surface.Quad(FMath::Lerp(P,X,V0),FMath::Lerp(Q,Y,V0),FMath::Lerp(Q,Y,V1),FMath::Lerp(P,X,V1),
      {U0,V0*L},{U1,V0*L},{U1,V1*L},{U0,V1*L},W0,W0,W1,W1,Out,Transform);
    }
   }
  }
 }
 // 内部折点不生成端盖，只有整座海堤首尾封闭。
 for(int32 End=0;End<2;++End)
 {
  const auto P=Profile(End?Path.Num()-1:0);
  const FVector Out=End?(Path.Last()-Path[Path.Num()-2]):Path[0]-Path[1];
  Land.Quad(P[0],P[1],P[2],P[3],{0,0},{Half*.02,0},{(Half*2.+SeaRun)/100.,H/100.},{-LandRun/100.,H/100.},0,0,Wet(1),Wet(1),Out,Transform);
 }
 auto* Mesh=CastChecked<ULxCompactProceduralMeshComponent>(WallMesh);
 Mesh->SetVisualMeshSection(0,MoveTemp(Land.Section));Mesh->SetVisualMeshSection(1,MoveTemp(Sea.Section));
 WallMesh->SetCollisionEnabled(bCollision?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
 if(!bPreview) WallMesh->SetCollisionConvexMeshes(Hulls);
 WallGeometryInputs=MoveTemp(Inputs);SeawallDiagnostic.Reset();GeneratedLength=FMath::RoundToFloat(Distances.Last())/100.f;
 WallOptimizedMesh->MarkSourceDirty();WallOptimizedMesh->Synchronize(WallMesh);
}
