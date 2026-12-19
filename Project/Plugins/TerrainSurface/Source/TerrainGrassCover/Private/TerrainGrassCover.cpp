#include "TerrainGrassCoverToken.h"
#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "Containers/Ticker.h"
#include "Misc/CoreDelegates.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/BufferArchive.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "LandscapeGrassType.h"
#endif

namespace
{
/** 地形水平采样间隔为 1.00 米，持久化矩形用栅格坐标表示。 */
constexpr double Cell=100.0;
/** 文件格式标识，避免误读其他二进制文件。 */
constexpr uint32 Magic=0x31564347;
/** 只服务主关卡，不向测试地图注册排除范围。 */
bool IsMain(const UWorld* W)
{
    return W && W->GetOutermost()->GetName().StartsWith(TEXT("/Game/项目内容/关卡/")) && W->GetName().EndsWith(TEXT("勇者大陆地图"));
}
/** 取得项目插件内随游戏打包的遮挡文件。 */
FString DataPath()
{
    return IPluginManager::Get().FindPlugin(TEXT("TerrainSurface"))->GetBaseDir()/TEXT("Resources/GrassCover.bin");
}

/** 管理已烘焙的网格覆盖投影与引擎原生地形草排除盒。 */
class FGrassCoverModule final : public IModuleInterface
{
    /** 经过合并的世界空间排除区域。 */
    TArray<FBox> Boxes;
    /** 只为观察点附近的区域持有引擎排除标识。 */
    TMap<int32,TStrongObjectPtr<UObject>> Active;
    /** 上次更新时的观察位置分组。 */
    TSet<FIntPoint> Previous;
    /** 定时刷新已激活的空间区域。 */
    FTSTicker::FDelegateHandle TickHandle;
    /** 在引擎销毁 UObject 之前注销排草标识。 */
    FDelegateHandle EngineExitHandle;
    /** 停止新增排除盒，并在其 UObject 标识仍有效时移除已有登记。 */
    void ReleaseCover()
    {
        if(TickHandle.IsValid()){FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);TickHandle.Reset();}
        Clear();
    }
#if WITH_EDITOR
    /** 供静态场景改动后重新烘焙的命令。 */
    IConsoleObject* BakeCommand=nullptr;
#endif
    /** 清除当前模块注册的区域，不动其他系统的排除盒。 */
    void Clear()
    {
        for(auto& It:Active) ALandscapeProxy::RemoveExclusionBox(It.Value.Get());
        Active.Empty(); Previous.Empty();
    }
    /** 读取烘焙文件并验证矩形数与文件长度。 */
    void Read()
    {
        TArray<uint8> Bytes;
        if(!FFileHelper::LoadFileToArray(Bytes,*DataPath()) || Bytes.Num()<8) return;
        FMemoryReader R(Bytes); uint32 Id; int32 Count; R<<Id<<Count;
        if(Id!=Magic || Count<0 || int64(Count)*24+8!=Bytes.Num()) return;
        Clear(); Boxes.Reset(Count);
        for(int32 I=0;I<Count;++I)
        {
            int32 X,Y,U,V; float Z0,Z1; R<<X<<Y<<U<<V<<Z0<<Z1;
            Boxes.Emplace(FVector(X*Cell-.1,Y*Cell-.1,Z0),FVector(U*Cell+.1,V*Cell+.1,Z1));
        }
    }
    /** 在实际可见距离之外留出预加载余量，避免全大陆同时参与排除测试。 */
    bool Tick(float)
    {
        if(!GEngine || Boxes.IsEmpty()) return true;
        TSet<FIntPoint> Cells;
        auto Add=[&](const FVector& P){ Cells.Add(FIntPoint(FMath::FloorToInt(P.X/10000.),FMath::FloorToInt(P.Y/10000.))); };
        for(const FWorldContext& C:GEngine->GetWorldContexts())
        {
            UWorld* W=C.World(); if(!IsMain(W) || W->GetNetMode()==NM_DedicatedServer) continue;
            for(const FVector& P:W->ViewLocationsRenderedLastFrame) Add(P);
#if WITH_EDITOR
            if(W->WorldType==EWorldType::Editor && GCurrentLevelEditingViewportClient) Add(GCurrentLevelEditingViewportClient->GetViewLocation());
#endif
        }
        if(Previous.Num()==Cells.Num() && Cells.Includes(Previous)) return true;
        Previous=Cells;
        for(int32 I=0;I<Boxes.Num();++I)
        {
            const FBox& B=Boxes[I]; bool Near=false;
            for(const FIntPoint& P:Cells)
            {
                const double X=(P.X+.5)*10000.,Y=(P.Y+.5)*10000.;
                if(X>B.Min.X-120000. && X<B.Max.X+120000. && Y>B.Min.Y-120000. && Y<B.Max.Y+120000.) { Near=true; break; }
            }
            if(Near && !Active.Contains(I))
            {
                UObject* Key=NewObject<UTerrainGrassCoverToken>(GetTransientPackage());
                Active.Add(I,TStrongObjectPtr<UObject>(Key)); ALandscapeProxy::AddExclusionBox(Key,B);
            }
            else if(!Near && Active.Contains(I))
            {
                ALandscapeProxy::RemoveExclusionBox(Active[I].Get()); Active.Remove(I);
            }
        }
        return true;
    }
#if WITH_EDITOR
    /** 忽略地形自身、装饰植被、编辑器辅助网格及远景替身。 */
    static bool Accept(const AActor* A,const UStaticMeshComponent* C)
    {
        if(!C->GetStaticMesh() || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || C->IsEditorOnly() || !C->bRenderInMainPass) return false;
        const FString N=C->GetStaticMesh()->GetName();
        if(N.Contains(TEXT("Tree")) || N.Contains(TEXT("Flower")) || N.Contains(TEXT("Grass")) || N.Contains(TEXT("Bush")) ||
           N.Contains(TEXT("Plant")) || N.Contains(TEXT("树冠")) || N.Contains(TEXT("松冠")) || N.Contains(TEXT("草丛"))) return false;
        return true;
    }
    /** 从地表上方实际三角形构建覆盖图，再将连续单元合并为矩形。 */
    void Bake()
    {
        UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr; if(!IsMain(W)) return;
        ALandscape* Land=nullptr;
        for(TActorIterator<ALandscape> It(W);It;++It) if(It->GetActorLabel()==TEXT("大陆基础地形")) Land=*It;
        if(!Land) return;
        TMap<FIntPoint,float> Tops;
        int32 Objects=0;
        for(TActorIterator<AActor> It(W);It;++It)
        {
            AActor* A=*It;
            if(A->IsA<ALandscapeProxy>() || A->IsHidden() || A->IsEditorOnly() || A->GetClass()->GetName().Contains(TEXT("WaterBody"))) continue;
            const FString Folder=A->GetFolderPath().ToString();
            if(Folder.StartsWith(TEXT("大陆远景")) || Folder.StartsWith(TEXT("海洋与天空")) || Folder.StartsWith(TEXT("野外裂境")) || Folder.Contains(TEXT("试验岛"))) continue;
            TInlineComponentArray<UStaticMeshComponent*> Comps(A);
            for(UStaticMeshComponent* C:Comps)
            {
                if(!Accept(A,C)) continue;
                UStaticMesh* M=C->GetStaticMesh(); const FStaticMeshRenderData* RD=M->GetRenderData();
                if(!RD || RD->LODResources.IsEmpty()) continue;
                const auto& L=RD->LODResources.Last(); const auto& VB=L.VertexBuffers.PositionVertexBuffer;
                if(!VB.GetNumVertices() || !L.IndexBuffer.GetNumIndices()) continue;
                auto* ISM=Cast<UInstancedStaticMeshComponent>(C); const int32 Num=ISM?ISM->GetInstanceCount():1;
                const auto Ind=L.IndexBuffer.GetArrayView();
                TArray<FVector> V; V.SetNumUninitialized(VB.GetNumVertices());
                for(int32 J=0;J<Num;++J)
                {
                    FTransform T=C->GetComponentTransform(); if(ISM && !ISM->GetInstanceTransform(J,T,true)) continue;
                    ++Objects;
                    for(int32 K=0;K<V.Num();++K) V[K]=T.TransformPosition(FVector(VB.VertexPosition(K)));
                    for(const auto& S:L.Sections)
                    {
                        const auto* Mat=C->GetMaterial(S.MaterialIndex);
                        if(!Mat || IsTranslucentBlendMode(Mat->GetBlendMode())) continue;
                        for(uint32 K=S.FirstIndex;K<S.FirstIndex+3*S.NumTriangles;K+=3)
                        {
                            FVector P=V[Ind[K]],Q=V[Ind[K+1]],R=V[Ind[K+2]];
                            const FVector Normal=(Q-P)^(R-P);
                            if(FMath::Abs(Normal.Z)<.01) continue;
                            if(Normal.Z<0) Swap(Q,R);
                            const int32 X0=FMath::FloorToInt(FMath::Min3(P.X,Q.X,R.X)/Cell), X1=FMath::FloorToInt(FMath::Max3(P.X,Q.X,R.X)/Cell);
                            const int32 Y0=FMath::FloorToInt(FMath::Min3(P.Y,Q.Y,R.Y)/Cell), Y1=FMath::FloorToInt(FMath::Max3(P.Y,Q.Y,R.Y)/Cell);
                            auto Inside=[](const FVector& U,const FVector& B,double X,double Y)
                            { return (B.X-U.X)*(Y-U.Y)-(B.Y-U.Y)*(X-U.X)>=-Cell*.5*(FMath::Abs(B.X-U.X)+FMath::Abs(B.Y-U.Y)); };
                            const float Highest=FMath::Max3(P.Z,Q.Z,R.Z);
                            for(int32 Y=Y0;Y<=Y1;++Y) for(int32 X=X0;X<=X1;++X)
                            {
                                const double H=(X+.5)*Cell,D=(Y+.5)*Cell;
                                if(!Inside(P,Q,H,D)||!Inside(Q,R,H,D)||!Inside(R,P,H,D)) continue;
                                const float Z=FMath::Min(Highest,float(P.Z-(Normal.X*(H-P.X)+Normal.Y*(D-P.Y))/Normal.Z+
                                    .5*Cell*(FMath::Abs(Normal.X)+FMath::Abs(Normal.Y))/FMath::Abs(Normal.Z)));
                                float& Max=Tops.FindOrAdd(FIntPoint(X,Y),-MAX_flt); Max=FMath::Max(Max,Z);
                            }
                        }
                    }
                }
            }
        }
        TArray<FIntPoint> Keys;
        for(auto It=Tops.CreateIterator();It;++It)
        {
            const auto K=It.Key(); auto Z=Land->GetHeightAtLocation(FVector((K.X+.5)*Cell,(K.Y+.5)*Cell,0));
            if(!Z.IsSet() || It.Value()<Z.GetValue()-10.) { It.RemoveCurrent(); continue; }
            It.Value()=Z.GetValue(); Keys.Add(K);
        }
        if(Keys.IsEmpty()) return;
        Keys.Sort([](const FIntPoint& A,const FIntPoint& B){ return A.Y==B.Y?A.X<B.X:A.Y<B.Y; });
        /** 以格点边界和地形高度区间记录一个不规则覆盖区内的连续矩形。 */
        struct FRect { int32 X,Y,U,V; float Lo,Hi; };
        TArray<FRect> Rects; TMap<FIntPoint,int32> Last;
        for(int32 K=0;K<Keys.Num();)
        {
            const FIntPoint P=Keys[K++]; int32 U=P.X+1;float Lo=Tops[P],Hi=Lo;
            while(K<Keys.Num() && Keys[K].Y==P.Y && Keys[K].X==U) { float Z=Tops[Keys[K++]];Lo=FMath::Min(Lo,Z);Hi=FMath::Max(Hi,Z);++U; }
            const FIntPoint Span(P.X,U); int32* Prior=Last.Find(Span);
            if(Prior && Rects[*Prior].V==P.Y)
            {
                auto& B=Rects[*Prior]; ++B.V;B.Lo=FMath::Min(B.Lo,Lo);B.Hi=FMath::Max(B.Hi,Hi);
            }
            else Last.Add(Span,Rects.Add({P.X,P.Y,U,P.Y+1,Lo,Hi}));
        }
        FBufferArchive Out; uint32 Id=Magic;int32 N=Rects.Num();Out<<Id<<N;
        for(auto& B:Rects){float Z0=B.Lo-500.,Z1=B.Hi+500.;Out<<B.X<<B.Y<<B.U<<B.V<<Z0<<Z1;}
        if(FFileHelper::SaveArrayToFile(Out,*DataPath())) { Read();Tick(0); UE_LOG(LogTemp,Display,TEXT("GrassCover bake: %d meshes, %d covered cells, %d rectangles, %d active"),Objects,Keys.Num(),N,Active.Num()); }
    }
#endif
public:
    /** 载入数据并注册运行时刷新与编辑器命令。 */
    virtual void StartupModule() override
    {
        EngineExitHandle=FCoreDelegates::OnEnginePreExit.AddRaw(this,&FGrassCoverModule::ReleaseCover);
        Read(); TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this,&FGrassCoverModule::Tick),.50f);
#if WITH_EDITOR
        BakeCommand=IConsoleManager::Get().RegisterConsoleCommand(TEXT("TerrainGrassCover.Bake"),TEXT("重新烘焙主关卡已加载静态网格对地形草的遮挡。"),FConsoleCommandDelegate::CreateRaw(this,&FGrassCoverModule::Bake),ECVF_Default);
#endif
    }
    /** 释放本模块持有的全部排除标识。 */
    virtual void ShutdownModule() override
    {
        FCoreDelegates::OnEnginePreExit.Remove(EngineExitHandle);
        ReleaseCover();
#if WITH_EDITOR
        if(BakeCommand) IConsoleManager::Get().UnregisterConsoleObject(BakeCommand);
#endif
    }
};
}
IMPLEMENT_MODULE(FGrassCoverModule,TerrainGrassCover)
