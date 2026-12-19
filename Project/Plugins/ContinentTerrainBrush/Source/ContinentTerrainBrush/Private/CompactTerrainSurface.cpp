#include "CompactTerrainSurface.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace ContinentProxy
{
using namespace UE::Geometry;
bool CompactTerrainSurface(const FDynamicMesh3& Source, FDynamicMesh3& Out)
{
    constexpr int32 Side=32;
    constexpr double Step=4000.00; // 局部网格坐标为厘米，远景单元边长 40.00 米。
    const auto Bounds=Source.GetBounds();
    if (!FMath::IsNearlyEqual(Bounds.Width(),Step*Side,1.0) || !FMath::IsNearlyEqual(Bounds.Height(),Step*Side,1.0)) return false;
    const auto* Normals=Source.HasAttributes()?Source.Attributes()->PrimaryNormals():nullptr;
    const auto* UVs=Source.HasAttributes()?Source.Attributes()->PrimaryUV():nullptr;
    if(!Normals || !UVs) return false;
    /** 原三角形及外侧四条边，按 XY 坐标排序后拼接相邻单元。 */
    struct FCell
    {
        TArray<int32> Faces; // 单元内所有源三角形。
        bool bKeep=false; // 有原始细节时保留整个单元。
    };
    TArray<FCell> Cells; Cells.SetNum(Side*Side);
    TArray<int32> NormalIDs,UVIds,OutIDs;
    NormalIDs.Init(-1,Source.MaxVertexID()); UVIds.Init(-1,Source.MaxVertexID()); OutIDs.Init(-1,Source.MaxVertexID());
    TMap<FIntPoint,int32> Grid;
    const auto Key=[&](FVector P){return FIntPoint(FMath::RoundToInt((P.X-Bounds.Min.X)/1000.0),FMath::RoundToInt((P.Y-Bounds.Min.Y)/1000.0));};
    for(int32 T:Source.TriangleIndicesItr())
    {
        auto V=Source.GetTriangle(T);
        const auto P=(Source.GetVertex(V.A)+Source.GetVertex(V.B)+Source.GetVertex(V.C))/3;
        auto& C=Cells[FMath::Clamp(FMath::FloorToInt((P.X-Bounds.Min.X)/Step),0,Side-1)+
            Side*FMath::Clamp(FMath::FloorToInt((P.Y-Bounds.Min.Y)/Step),0,Side-1)];
        C.Faces.Add(T);
        if(!Normals->IsSetTriangle(T) || !UVs->IsSetTriangle(T)) return false;
        for(int I=0;I<3;++I)
        {
            const int32 Id=V[I];
            NormalIDs[Id]=Normals->GetTriangle(T)[I]; UVIds[Id]=UVs->GetTriangle(T)[I];
            const auto Pos=Source.GetVertex(Id); const auto K=Key(Pos);
            if(FMath::Abs(Pos.X-Bounds.Min.X-1000*K.X)>0.1 || FMath::Abs(Pos.Y-Bounds.Min.Y-1000*K.Y)>0.1) C.bKeep=true;
            else Grid.Add(K,Id);
        }
    }
    for(int Y=0;Y<Side;++Y) for(int X=0;X<Side;++X)
    {
        auto& C=Cells[X+Y*Side];
        C.bKeep |= C.Faces.Num()!=32;
        if(C.bKeep) continue;
        const FIntPoint K(4*X,4*Y);
        const int32* A=Grid.Find(K), *B=Grid.Find(K+FIntPoint(0,4)), *D=Grid.Find(K+FIntPoint(4,4)), *E=Grid.Find(K+FIntPoint(4,0));
        if(!A || !B || !D || !E){C.bKeep=true; continue;}
        const double H0=Source.GetVertex(*A).Z,H1=Source.GetVertex(*B).Z,H2=Source.GetVertex(*D).Z,H3=Source.GetVertex(*E).Z;
        for(int J=0;J<=4 && !C.bKeep;++J) for(int I=0;I<=4;++I)
        {
            const int32* Id=Grid.Find(K+FIntPoint(I,J));
            const double U=I*0.25,V=J*0.25;
            const double H=U<V ? H0+(H1-H0)*V+(H2-H1)*U : H0+(H3-H0)*U+(H2-H3)*V;
            if(!Id || FMath::Abs(Source.GetVertex(*Id).Z-H)>50.0){C.bKeep=true;break;}
        }
    }
    Out.EnableAttributes();
    const auto Vertex=[&](int32 Id)
    {
        if(OutIDs[Id]!=-1) return OutIDs[Id];
        OutIDs[Id]=Out.AppendVertex(Source.GetVertex(Id));
        Out.Attributes()->PrimaryNormals()->AppendElement(Normals->GetElement(NormalIDs[Id]));
        Out.Attributes()->PrimaryUV()->AppendElement(UVs->GetElement(UVIds[Id]));
        return OutIDs[Id];
    };
    const auto Face=[&](int32 A,int32 B,int32 C)
    {
        FIndex3i V(Vertex(A),Vertex(B),Vertex(C));
        const int32 Id=Out.AppendTriangle(V);
        if(Id<0) return false;
        Out.Attributes()->PrimaryNormals()->SetTriangle(Id,V);
        Out.Attributes()->PrimaryUV()->SetTriangle(Id,V);
        return true;
    };
    for(int Y=0;Y<Side;++Y) for(int X=0;X<Side;++X)
    {
        const auto& C=Cells[X+Y*Side];
        if(C.bKeep)
        {
            for(int32 T:C.Faces){const auto V=Source.GetTriangle(T); if(!Face(V.A,V.B,V.C)) return false;}
            continue;
        }
        const FIntPoint K(X*4,Y*4);
        const FIntPoint Corners[]={K,K+FIntPoint(0,4),K+FIntPoint(4,4),K+FIntPoint(4,0)};
        const bool Stitch[]={X==0 || Cells[X-1+Y*Side].bKeep,Y==Side-1 || Cells[X+(Y+1)*Side].bKeep,
            X==Side-1 || Cells[X+1+Y*Side].bKeep,Y==0 || Cells[X+(Y-1)*Side].bKeep};
        TArray<int32,TInlineAllocator<16>> Ring;
        for(int32 I=0;I<4;++I)
        {
            const int32 Count=Stitch[I]?4:1;
            for(int32 J=0;J<Count;++J) Ring.Add(Grid.FindChecked(Corners[I]+(Corners[(I+1)%4]-Corners[I])*J/Count));
        }
        if(Ring.Num()==4){if(!Face(Ring[0],Ring[1],Ring[2]) || !Face(Ring[0],Ring[2],Ring[3])) return false;}
        else
        {
            const int32 Middle=Grid.FindChecked(K+FIntPoint(2,2));
            for(int32 I=0;I<Ring.Num();++I) if(!Face(Middle,Ring[I],Ring[(I+1)%Ring.Num()])) return false;
        }
    }
    return true;
}
}
