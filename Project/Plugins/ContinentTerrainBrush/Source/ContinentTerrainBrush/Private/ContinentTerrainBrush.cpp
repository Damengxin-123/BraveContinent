#include "Modules/ModuleManager.h"
#include "TerrainProxySync.h"
#include "StaticMeshAttributes.h"
#include "Engine/StaticMesh.h"
#include "EdMode.h"
#include "LevelEditor.h"
#include "LevelEditorViewport.h"
#include "SLevelViewport.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/HLOD/HLODSourceActors.h"
#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "EditorModeRegistry.h"
#include "EditorViewportClient.h"
#include "EngineUtils.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "Editor.h"
#include "GameFramework/WorldSettings.h"
#include "InputCoreTypes.h"
#include "ScopedTransaction.h"
#include "SceneManagement.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"
#include "Components/DynamicMeshComponent.h"
#include "Modifiers/MeshPartitionMeshProvider.h"
#include "MeshPartitionPreviewSection.h"
#include "MeshPartition.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "DummyViewport.h"
#include "EditorModeManager.h"
#include "Misc/ScopeExit.h"
#endif

namespace
{
using namespace UE::Geometry;
using UE::MeshPartition::UMeshProviderModifier;

/** 在世界水平面上计算同一笔印，连同法线按高度场梯度一起变换。 */
bool Stamp(FDynamicMesh3& Mesh, const FTransform& Transform, FVector Center, double Radius, double Height,
    TOptional<double> TargetZ = {}, double FlattenAlpha = 0.0)
{
    bool bChanged = false;
    auto* Normals = Mesh.HasAttributes() ? Mesh.Attributes()->PrimaryNormals() : nullptr;
    TArray<int32> Elements;
    for (int32 Vertex : Mesh.VertexIndicesItr())
    {
        FVector P = Transform.TransformPosition(Mesh.GetVertex(Vertex));
        const FVector2D Delta(P.X - Center.X, P.Y - Center.Y);
        const double Weight = 1.0 - Delta.SizeSquared() / (Radius * Radius);
        if (Weight <= 0.0) continue;
        double DeltaZ = Height * Weight * Weight;
        FVector2D Slope = Delta * (-4.0 * Height * Weight / (Radius * Radius));
        double NormalScale = 1.0;
        if (TargetZ)
        {
            // 内半径为平台，外半径用平滑阶跃衔接原坡；同一笔始终使用同一世界标高。
            const double Distance = Delta.Size();
            const double U = FMath::Clamp(2.0 * (1.0 - Distance / Radius), 0.0, 1.0);
            const double Blend = FlattenAlpha * U * U * (3.0 - 2.0 * U);
            const double Difference = *TargetZ - P.Z;
            DeltaZ = Difference * Blend;
            if (FMath::Abs(DeltaZ) < 0.000001) continue;
            NormalScale = 1.0 - Blend;
            Slope = Delta.GetSafeNormal() * (-12.0 * U * (1.0 - U) * FlattenAlpha * Difference / Radius);
        }
        P.Z += DeltaZ;
        Mesh.SetVertex(Vertex, Transform.InverseTransformPosition(P));
        // 以逆转置变换处理非均匀缩放，保留原来的硬边与接缝法线。
        const auto Tilt = [&](FVector N)
        {
            N = Transform.GetRotation().RotateVector(N / Transform.GetScale3D());
            N.X = NormalScale * N.X - N.Z * Slope.X;
            N.Y = NormalScale * N.Y - N.Z * Slope.Y;
            return FVector3f((Transform.GetRotation().UnrotateVector(N) * Transform.GetScale3D()).GetSafeNormal());
        };
        if (Normals)
        {
            Elements.Reset();
            Normals->GetVertexElements(Vertex, Elements);
            for (int32 Element : Elements)
                Normals->SetElement(Element, Tilt(FVector(Normals->GetElement(Element))));
        }
        if (Mesh.HasVertexNormals()) Mesh.SetVertexNormal(Vertex, Tilt(FVector(Mesh.GetVertexNormal(Vertex))));
        bChanged = true;
    }
    return bChanged;
}

/** 当前视口可选择的地形笔刷。 */
enum class EBrushKind : uint8 { Sculpt, Smooth, Flatten };

/** 已加载的基底及只在本笔存在的预览。 */
struct FBrushTile
{
    TWeakObjectPtr<UMeshProviderModifier> Source; // 分区编辑源。
    FWorldPartitionHandle Handle; // 尚未加载的地形基底描述。
    FWorldPartitionReference Pin; // 笔画期间保留命中的分区源。
    FBox Bounds{ForceInit}; // 落笔时的世界范围。
    TUniquePtr<FDynamicMeshAABBTree3> Tree; // 本笔拾取原始表面的加速树。
    TStrongObjectPtr<UDynamicMeshComponent> Preview; // 无碰撞且不保存的预览。
};

/** 视口覆盖层中的笔刷轮廓，和半径面板使用同一套 DPI 坐标。 */
class SBrushOutline final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SBrushOutline) {} SLATE_END_ARGS()
    /** 圆环只负责绘制，所有鼠标输入继续传递到地形视口。 */
    void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }
    TArray<FVector2f> Points; // 以视口宽高归一化的投影坐标。
    /** 根据当前视口尺寸将投影轮廓绘制在场景上方。 */
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
        int32 Layer, const FWidgetStyle&, bool) const override
    {
        if (Points.Num() < 2) return Layer;
        TArray<FVector2f> Local;
        Local.Reserve(Points.Num());
        for (FVector2f P : Points) Local.Add(P * FVector2f(G.GetLocalSize()));
        FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Local, ESlateDrawEffect::None, FLinearColor::Red, true, 2.5f);
        return Layer;
    }
    /** 随视口覆盖层拉伸。 */
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
};

/** 直接在关卡视口接收笔画，无需选择 Actor。 */
class FContinentBrushMode final : public FEdMode
{
#if WITH_DEV_AUTOMATION_TESTS
    friend class FContinentBrushSeamTest;
#endif
    TArray<FBrushTile> Tiles; // 当前笔画可编辑的已加载区块。
    TSet<TWeakObjectPtr<AActor>> Hidden; // 本笔临时隐藏的原生分区预览。
    TOptional<FVector> Last; // 上一个笔印中心。
    TOptional<FVector> Cursor; // 可见笔刷位置。
    FViewport* Active = nullptr; // 接收本次拖动的视口。
    double Radius = 50.00 * 100.00; // 默认半径 50.00 米。

    FViewport* HoverView = nullptr; // 当前显示笔刷圈的视口。
    TOptional<FIntPoint> PendingHover; // 等待下一帧处理的最近悬停像素。
    double NextHover = 0.0; // 下一次允许拾取的时间，单位秒。
    double Strength = 1.00; // 每枚笔印中心的高度变化，单位米。
    EBrushKind Kind = EBrushKind::Sculpt; // 当前笔刷。
    double BrushRadii[3] = {5000.0,5000.0,5000.0}; // 各笔刷上次使用的半径，内部为厘米。
    double FlattenStrength = 100.0; // 每个笔印向目标高度靠拢的百分比。
    bool bFixedHeight = false; // 使用指定世界高度。
    double FixedHeightMeters = 0.0; // 指定标高，单位米。
    TOptional<double> StrokeTarget; // 本次平整笔画锁定的世界高度，内部为厘米。
    TSet<UDynamicMeshComponent*> PendingPreviews; // 同一批笔印需要刷新的临时组件。
    double SmoothStrength = 50.0; // 向邻域均高靠拢的百分比。
    double FilterMeters = 10.00; // 平滑核沿水平坐标轴的采样距离，单位米。
    double HoldTime = 0.00; // 鼠标静止后累计的秒数。
    TWeakObjectPtr<UE::MeshPartition::AMeshPartition> HitPartition; // 光标实际命中的地形分区。
    TMap<FGuid, FWorldPartitionReference> EditedBases; // 在模式内保留编辑过的近景基底。
    TSet<TWeakObjectPtr<UStaticMeshComponent>> FarParts; // 近景替代的远景组件。
    TWeakPtr<SLevelViewport> PanelHost; // 参数面板所属的视口。
    TSharedPtr<SBrushOutline> Outline; // 不参与命中测试的笔刷圈。
    TSharedPtr<SWidget> Panel; // 退出模式时移除的面板。

    /** 仅遮住当前区块对应的远景网格，保留同一代理里的其他区块。 */
    void ShowNearTile(UMeshProviderModifier* Source, const FBox& Box)
    {
        UWorld* World = Source->GetWorld();
        const FGuid Guid = Source->GetOwner()->GetActorGuid();
        if (!World->GetWorldPartition() || EditedBases.Contains(Guid)) return;
        EditedBases.Emplace(Guid, FWorldPartitionReference(World->GetWorldPartition(), Guid));
        for (auto* Part : ContinentProxy::Find(Source))
        {
            if (!ContinentProxy::IsDedicated(Box,Part->Bounds.GetBox()) || !Part->IsVisibleInEditor()) continue;
            FarParts.Add(Part);
            Part->SetIsTemporarilyHiddenInEditor(true);
        }
    }

    /** 还原本模式接管的远景，并释放近景加载引用。 */
    void RestoreFarTiles()
    {
        for (auto Weak : FarParts) if (auto* Part = Weak.Get()) Part->SetIsTemporarilyHiddenInEditor(false);
        FarParts.Reset();
        EditedBases.Reset();
    }

    /** 收集项目中已加载的地形基底及边界。 */
    void Collect(UWorld* World)
    {
        Tiles.Reset();
        TSet<FGuid> Loaded;
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            auto* Source = Cast<UMeshProviderModifier>(It->GetRootComponent());
            if (!Source || !Source->GetMesh() || !Source->GetMesh()->TriangleCount()) continue;
            FBrushTile& Tile = Tiles.AddDefaulted_GetRef();
            Loaded.Add(It->GetActorGuid());
            Tile.Source = Source;
            for (const FBox& Box : Source->ComputeBounds()) Tile.Bounds += Box;
        }
        if (UWorldPartition* Partition = World->GetWorldPartition())
            FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(Partition, [&](const FWorldPartitionActorDescInstance* Desc)
            {
                if (!Desc->GetActorIsEditorOnly() || Loaded.Contains(Desc->GetGuid())) return true;
                const FString Label = Desc->GetActorLabel().ToString();
                FString Prefix, Y, Name, X;
                if (!Label.Split(TEXT("_"), &Prefix, &Y, ESearchCase::CaseSensitive, ESearchDir::FromEnd)
                    || !Prefix.Split(TEXT("_"), &Name, &X, ESearchCase::CaseSensitive, ESearchDir::FromEnd)
                    || !X.IsNumeric() || !Y.IsNumeric()) return true;
                auto& Tile = Tiles.AddDefaulted_GetRef();
                Tile.Handle = FWorldPartitionHandle(Desc->GetContainerInstance(), Desc->GetGuid());
                Tile.Bounds = Desc->GetEditorBounds();
                return true;
            });
    }

    /** 按射线或笔印范围加载区块，保留编辑源直到笔画结束。 */
    static UMeshProviderModifier* Resolve(FBrushTile& Tile)
    {
        if (!Tile.Source.IsValid() && Tile.Handle.IsValid())
        {
            Tile.Pin = FWorldPartitionReference(Tile.Handle->GetContainerInstance(), Tile.Handle->GetGuid());
            if (AActor* Actor = Tile.Pin.GetActor()) Tile.Source = Cast<UMeshProviderModifier>(Actor->GetRootComponent());
        }
        return Tile.Source.Get();
    }

    /** 从视口射线找出最近的基底表面，忽略场景摆件。 */
    TOptional<FVector> Pick(FEditorViewportClient* Client, int32 X, int32 Y)
    {
        FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Client->Viewport, Client->GetScene(), Client->EngineShowFlags));
        const FSceneView* Scene = Client->CalcSceneView(&Family);
        if (!Scene) return {};
        const FViewportCursorLocation Ray(Scene, Client, X, Y);
        const FVector Start = Ray.GetOrigin(), Dir = Ray.GetDirection();
        double Best = WORLD_MAX;
        TOptional<FVector> Hit;
        for (FBrushTile& Tile : Tiles)
        {
            if (!FMath::LineBoxIntersection(Tile.Bounds.ExpandBy(1.0), Start, Start + Dir * Best, Dir * Best)) continue;
            auto* Source = Resolve(Tile);
            if (!Source || !Source->GetMesh()) continue;
            const FTransform& T = Source->GetComponentTransform();
            FRay3d Local(T.InverseTransformPosition(Start), T.InverseTransformVector(Dir).GetSafeNormal());
            if (!Tile.Tree) Tile.Tree = MakeUnique<FDynamicMeshAABBTree3>(Source->GetMesh(), true);
            double Distance;
            int32 Triangle;
            if (!Tile.Tree->FindNearestHitTriangle(Local, Distance, Triangle)) continue;
            const FVector Point = T.TransformPosition(Local.PointAt(Distance));
            const double Depth = FVector::DotProduct(Point - Start, Dir);
            if (Depth >= 0 && Depth < Best) { Best = Depth; Hit = Point; HitPartition = Source->GetAffectedMeshPartition(); }
        }
        return Hit;
    }

    /** 用同一个世界坐标识别区块公共边上的采样点。 */
    static FInt64Point SampleKey(FVector2D P)
    {
        return {FMath::RoundToInt64(P.X*1000.0),FMath::RoundToInt64(P.Y*1000.0)};
    }

    /** 相交区块的原始三角形用于定位，标高取自当前笔画的预览快照。 */
    static TOptional<double> ReadHeight(FVector2D P, const TArray<FBrushTile*>& Nearby)
    {
        for (FBrushTile* Tile : Nearby)
        {
            if (!Tile->Bounds.ExpandBy(0.01).IsInsideOrOnXY(FVector(P,0))) continue;
            auto* Source = Tile->Source.Get();
            const auto& T = Source->GetComponentTransform();
            const FRay3d Ray(T.InverseTransformPosition(FVector(P,Tile->Bounds.Max.Z+100.0)),
                T.InverseTransformVector(FVector(0,0,-1)).GetSafeNormal());
            if (!Tile->Tree) Tile->Tree = MakeUnique<FDynamicMeshAABBTree3>(Source->GetMesh(),true);
            double Distance;
            int32 Face;
            FVector3d Bary;
            if (!Tile->Tree->FindNearestHitTriangle(Ray,Distance,Face,Bary)) continue;
            const auto* Current = Tile->Preview ? Tile->Preview->GetMesh() : Source->GetMesh();
            return T.TransformPosition(Current->GetTriBaryPoint(Face,Bary.X,Bary.Y,Bary.Z)).Z;
        }
        return {};
    }

    /** 先计算全笔印的高度变化，再写回各块，避免区块遍历顺序影响结果。 */
    void Smooth(FVector Center, double Alpha)
    {
        if (Alpha <= 0.0) return;
        TArray<FBrushTile*> Nearby;
        for (auto& Tile : Tiles)
        {
            if (!Tile.Bounds.ExpandBy(Radius+0.01).IsInsideOrOnXY(Center)) continue;
            auto* Source=Resolve(Tile);
            if (Source && Source->GetMesh() && (!HitPartition.IsValid() || Source->GetAffectedMeshPartition()==HitPartition.Get()))
                Nearby.Add(&Tile);
        }
        TMap<FInt64Point,TOptional<double>> Samples;
        const auto HeightAt=[&](FVector2D P)
        {
            const auto Key=SampleKey(P);
            if (const auto* Existing=Samples.Find(Key)) return *Existing;
            return Samples.Add(Key,ReadHeight(P,Nearby));
        };
        TMap<FInt64Point,double> Offsets;
        TMap<FBrushTile*,TArray<int32>> Changed;
        const FVector2D XY(Center.X,Center.Y);
        const FVector2D Axes[]={{1,0},{0,1},{1,1},{1,-1}};
        for (auto* Tile : Nearby)
        {
            const auto& T=Tile->Source->GetComponentTransform();
            const auto* Mesh=Tile->Preview ? Tile->Preview->GetMesh() : Tile->Source->GetMesh();
            for (int32 V : Mesh->VertexIndicesItr())
            {
                const FVector World=T.TransformPosition(Mesh->GetVertex(V));
                const FVector2D P(World.X,World.Y);
                const double D=(P-XY).Size();
                if (D>=Radius) continue;
                const auto Key=SampleKey(P);
                if (!Offsets.Contains(Key))
                {
                    // 成对取样使平面和斜坡保持原高；洞口缺少任一侧时跳过这对样本。
                    const double Step=FMath::Min(FilterMeters*100.0,(Radius-D)/UE_SQRT_2);
                    double Sum=0.0;
                    int32 Count=1;
                    for (FVector2D Axis : Axes)
                    {
                        const auto A=HeightAt(P+Step*Axis), B=HeightAt(P-Step*Axis);
                        if (A && B) { Sum+=(*A-World.Z)+(*B-World.Z); Count+=2; }
                    }
                    const double Falloff=1.0-FMath::Square(D/Radius);
                    Offsets.Add(Key,Sum/Count*Falloff*Falloff*Alpha);
                }
                if (FMath::Abs(Offsets[Key])>0.0001) Changed.FindOrAdd(Tile).Add(V);
            }
        }
        // 从受影响三角形的高度差求坡度变化，在公共顶点汇总两侧贡献。
        TMap<FInt64Point,FVector> Gradients;
        for (auto& Entry : Changed)
        {
            const auto& T=Entry.Key->Source->GetComponentTransform();
            const auto* Mesh=Entry.Key->Preview ? Entry.Key->Preview->GetMesh() : Entry.Key->Source->GetMesh();
            TSet<int32> Faces;
            for (int32 V : Entry.Value) for (int32 Id : Mesh->VtxTrianglesItr(V)) Faces.Add(Id);
            for (int32 Id : Faces)
            {
                const auto Tri=Mesh->GetTriangle(Id);
                FVector P[3]; FInt64Point Keys[3];
                for (int32 I=0;I<3;++I)
                {
                    P[I]=T.TransformPosition(Mesh->GetVertex(Tri[I]));
                    Keys[I]=SampleKey(FVector2D(P[I].X,P[I].Y));
                    P[I].Z=Offsets.FindRef(Keys[I]);
                }
                FVector N=FVector::CrossProduct(P[1]-P[0],P[2]-P[0]);
                if (N.Z<0) N=-N;
                for (auto Key : Keys) Gradients.FindOrAdd(Key,FVector::ZeroVector)+=N;
            }
        }
        for (auto& Entry : Changed)
        {
            auto& Tile=*Entry.Key;
            auto* Source=Tile.Source.Get();
            const auto& T=Source->GetComponentTransform();
            FDynamicMesh3 Copy;
            if (!Tile.Preview) Copy=*Source->GetMesh();
            auto& Mesh=Tile.Preview ? *Tile.Preview->GetMesh() : Copy;
            auto* Normals=Mesh.HasAttributes()?Mesh.Attributes()->PrimaryNormals():nullptr;
            TArray<int32> Elements;
            for (int32 V : Entry.Value)
            {
                FVector P=T.TransformPosition(Mesh.GetVertex(V));
                const auto Key=SampleKey(FVector2D(P.X,P.Y));
                P.Z+=Offsets[Key];
                Mesh.SetVertex(V,T.InverseTransformPosition(P));
                const auto G=Gradients.FindRef(Key);
                if (G.Z<=UE_SMALL_NUMBER) continue;
                const auto Tilt=[&](FVector3f Old)
                {
                    FVector N=T.GetRotation().RotateVector(FVector(Old)/T.GetScale3D());
                    N.X+=N.Z*G.X/G.Z; N.Y+=N.Z*G.Y/G.Z;
                    return FVector3f((T.GetRotation().UnrotateVector(N)*T.GetScale3D()).GetSafeNormal());
                };
                if (Normals)
                {
                    Elements.Reset(); Normals->GetVertexElements(V,Elements);
                    for (int32 E : Elements) Normals->SetElement(E,Tilt(Normals->GetElement(E)));
                }
                if (Mesh.HasVertexNormals()) Mesh.SetVertexNormal(V,Tilt(Mesh.GetVertexNormal(V)));
            }
            RefreshPreview(Tile,Source,MoveTemp(Copy));
        }
    }

    /** 将一枚笔印分发到所有相交区块，只为真正变化的区块创建预览。 */
    void Paint(FVector Center, double Height, double Rate = 1.0)
    {
        // 将停笔时的时间分片换算为等效强度，避免刷新加快后力度突然增大。
        const auto Alpha = [Rate](double Percent){ return 1.0 - FMath::Pow(1.0 - Percent/100.0, Rate); };
        if (Kind == EBrushKind::Smooth) { Smooth(Center, Alpha(SmoothStrength)); return; }
        if (Kind == EBrushKind::Flatten && !StrokeTarget)
            StrokeTarget = bFixedHeight ? FixedHeightMeters * 100.0 : Center.Z;
        for (FBrushTile& Tile : Tiles)
        {
            if (!Tile.Bounds.ExpandBy(Radius).IsInsideOrOnXY(Center)) continue;
            auto* Source = Resolve(Tile);
            if (!Source || !Source->GetMesh()) continue;
            if (HitPartition.IsValid() && Source->GetAffectedMeshPartition() != HitPartition.Get()) continue;
            FDynamicMesh3 Copy;
            if (!Tile.Preview) Copy = *Source->GetMesh();
            FDynamicMesh3& Mesh = Tile.Preview ? *Tile.Preview->GetMesh() : Copy;
            if (!Stamp(Mesh, Source->GetComponentTransform(), Center, Radius, Height * Rate, StrokeTarget, Alpha(FlattenStrength))) continue;
            RefreshPreview(Tile,Source,MoveTemp(Copy));
        }
    }

    /** 雕刻和平滑共用预览对象、材质和远景遮蔽。 */
    void RefreshPreview(FBrushTile& Tile, UMeshProviderModifier* Source, FDynamicMesh3&& Copy)
    {
        if (Tile.Preview)
        {
            PendingPreviews.Add(Tile.Preview.Get());
            return;
        }
        ShowNearTile(Source, Tile.Bounds);
        Tile.Preview.Reset(NewObject<UDynamicMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient));
        auto* Preview = Tile.Preview.Get();
        Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Preview->SetWorldTransform(Source->GetComponentTransform());
        for (USceneComponent* Child : Source->GetAttachChildren())
            if (auto* Original = Cast<UDynamicMeshComponent>(Child))
                for (int32 I = 0; I < Original->GetNumMaterials(); ++I) Preview->SetMaterial(I, Original->GetMaterial(I));
        Preview->SetMesh(MoveTemp(Copy));
        Preview->RegisterComponentWithWorld(Source->GetWorld());
        if (auto* Section = Source->GetPreviewSection(); Section && !Section->IsTemporarilyHiddenInEditor())
        {
            Hidden.Add(Section);
            Section->SetIsTemporarilyHiddenInEditor(true);
        }
    }

    /** 在本次视口交互结束时一次性提交受影响组件的渲染更新。 */
    void FlushPreviews(FEditorViewportClient* Client)
    {
        for (auto* Preview : PendingPreviews) Preview->FastNotifyPositionsUpdated(true);
        PendingPreviews.Reset();
        Client->RequestRealTimeFrames(2);
        Client->Invalidate(false,false);
    }

    /** 把半径投影到当前鼠标位置，悬停与拖动都更新覆盖层。 */
    void UpdateOutline(FEditorViewportClient* Client, int32 X, int32 Y)
    {
        if (!Outline) return;
        Outline->Points.Reset();
        if (Cursor && PanelHost.IsValid() && &PanelHost.Pin()->GetLevelViewportClient() == Client)
        {
            FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Client->Viewport, Client->GetScene(), Client->EngineShowFlags));
            const FSceneView* Scene = Client->CalcSceneView(&Family);
            FVector2D Center;
            const FIntPoint Size = Client->Viewport->GetSizeXY();
            if (Scene && Size.X > 0 && Size.Y > 0 && Scene->WorldToPixel(*Cursor, Center))
                for (int32 I = 0; I <= 64; ++I)
                {
                    const double Angle = I * 2.0 * UE_PI / 64.0;
                    FVector2D Pixel;
                    if (Scene->WorldToPixel(*Cursor + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius, Pixel))
                        Outline->Points.Add(FVector2f((X + Pixel.X - Center.X) / Size.X, (Y + Pixel.Y - Center.Y) / Size.Y));
                }
        }
        Outline->Invalidate(EInvalidateWidgetReason::Paint);
    }

    /** 以固定空间间距补齐鼠标移动间的笔印。 */
    void Move(FEditorViewportClient* Client, FViewport* View, int32 X, int32 Y)
    {
        HoverView = View;
        Cursor = Pick(Client, X, Y);
        UpdateOutline(Client, X, Y);
        if (!Cursor) { Last.Reset(); return; }
        const double Height = (View->KeyState(EKeys::LeftShift) || View->KeyState(EKeys::RightShift)) ? -100.0 * Strength : 100.0 * Strength;
        if (!Last) { HoldTime = 0; Paint(*Cursor, Height); Last = Cursor; return; }
        const double Distance = FVector::Dist2D(*Last, *Cursor);
        const double Spacing = Radius * 0.20;
        const FVector Step = (*Cursor - *Last) * (Spacing / FMath::Max(Distance, Spacing));
        const int32 Count = FMath::FloorToInt(Distance / Spacing);
        if (Count > 0) HoldTime = 0;
        for (int32 I = 0; I < Count; ++I) { *Last += Step; Paint(*Last, Height); }
    }

    /** 统一恢复可见性，将所有改动合并为一条撤销记录。 */
    void Finish(bool bCommit)
    {
        PendingPreviews.Reset();
        StrokeTarget.Reset();
        for (auto& Weak : Hidden) if (auto* Actor = Weak.Get()) Actor->SetIsTemporarilyHiddenInEditor(false);
        Hidden.Reset();
        if (bCommit && Tiles.ContainsByPredicate([](const FBrushTile& Tile){ return Tile.Preview.IsValid(); }))
        {
            const FScopedTransaction Transaction(NSLOCTEXT("ContinentBrush", "Stroke", "跨区块地形笔画"));
            for (FBrushTile& Tile : Tiles)
                if (Tile.Source.IsValid() && Tile.Preview)
                {
                    ContinentProxy::Update(Tile.Source.Get(), Tile.Source->GetMesh(), *Tile.Preview->GetMesh());
                    Tile.Source->SetMesh(FDynamicMesh3(*Tile.Preview->GetMesh()), true);
                    Tile.Source->GetOwner()->MarkPackageDirty();
                }
        }
        for (FBrushTile& Tile : Tiles) if (Tile.Preview) Tile.Preview->DestroyComponent();
        Tiles.Reset();
        Active = nullptr;
        Last.Reset();
        Cursor.Reset();
    }

public:
    /** 在关卡视口提供米制半径和力度输入框。 */
    virtual void Enter() override
    {
        FEdMode::Enter();
        auto Host = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor").GetFirstActiveLevelViewport();
        if (!Host) return;
        PanelHost = Host;
        Host->AddOverlayWidget(SAssignNew(Outline, SBrushOutline));
        Panel = SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(10, 50, 10, 0)
            [ SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(8)[SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[SNew(SSegmentedControl<EBrushKind>)
                    .Value_Lambda([this]{return Kind;}).IsEnabled_Lambda([this]{return Active==nullptr;})
                    .OnValueChanged_Lambda([this](EBrushKind Brush)
                    {
                        BrushRadii[static_cast<uint8>(Kind)] = Radius;
                        Kind = Brush;
                        Radius = BrushRadii[static_cast<uint8>(Kind)];
                    })
                    + SSegmentedControl<EBrushKind>::Slot(EBrushKind::Sculpt).Text(FText::FromString(TEXT("雕刻")))
                    + SSegmentedControl<EBrushKind>::Slot(EBrushKind::Smooth).Text(FText::FromString(TEXT("平滑")))
                    + SSegmentedControl<EBrushKind>::Slot(EBrushKind::Flatten).Text(FText::FromString(TEXT("平整")))]
                + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("笔刷半径（米）")))]
                + SVerticalBox::Slot().AutoHeight()[SNew(SSpinBox<double>).MinValue(1.0).MaxValue(500.0)
                    .MinDesiredWidth(150).MinFractionalDigits(2).MaxFractionalDigits(2)
                    .Value_Lambda([this]{ return Radius / 100.0; }).OnValueChanged_Lambda([this](double V){ Radius = V * 100.0; })]
                + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text_Lambda([this]{
                    if (Kind==EBrushKind::Smooth) return FText::FromString(TEXT("平滑强度（%）"));
                    if (Kind==EBrushKind::Flatten) return FText::FromString(TEXT("平整强度（%）"));
                    return FText::FromString(TEXT("雕刻力度（米／笔印）"));
                })]
                + SVerticalBox::Slot().AutoHeight()[SNew(SSpinBox<double>).MinValue_Lambda([this]()->TOptional<double>{return Kind==EBrushKind::Sculpt?0.01:0.0;}).MaxValue(100.0)
                    .MinFractionalDigits(2).MaxFractionalDigits(2).Value_Lambda([this]{ return CurrentStrength(); })
                    .OnValueChanged_Lambda([this](double V){ CurrentStrength() = V; })]
                + SVerticalBox::Slot().AutoHeight()[SNew(SVerticalBox)
                    .Visibility_Lambda([this]{return Kind==EBrushKind::Smooth?EVisibility::Visible:EVisibility::Collapsed;})
                    + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("平滑采样距离（米）")))]
                    + SVerticalBox::Slot().AutoHeight()[SNew(SSpinBox<double>).MinValue(0.01).MaxValue(100.0)
                        .MinFractionalDigits(2).MaxFractionalDigits(2).Value_Lambda([this]{return FilterMeters;})
                        .OnValueChanged_Lambda([this](double V){FilterMeters=V;})]]
                + SVerticalBox::Slot().AutoHeight()[SNew(SVerticalBox)
                    .Visibility_Lambda([this]{return Kind==EBrushKind::Flatten?EVisibility::Visible:EVisibility::Collapsed;})
                    + SVerticalBox::Slot().AutoHeight()[SNew(SCheckBox)
                        .IsChecked_Lambda([this]{return bFixedHeight?ECheckBoxState::Checked:ECheckBoxState::Unchecked;})
                        .OnCheckStateChanged_Lambda([this](ECheckBoxState S){bFixedHeight=S==ECheckBoxState::Checked;})
                        .ToolTipText(FText::FromString(TEXT("未勾选时，每一笔使用落笔处的地面高度。")))
                        [SNew(STextBlock).Text(FText::FromString(TEXT("指定目标高度（米）")))]]
                    + SVerticalBox::Slot().AutoHeight()[SNew(SSpinBox<double>)
                        .Visibility_Lambda([this]{return bFixedHeight?EVisibility::Visible:EVisibility::Collapsed;})
                        .MinFractionalDigits(2).MaxFractionalDigits(2).Value_Lambda([this]{return FixedHeightMeters;})
                        .OnValueChanged_Lambda([this](double V){FixedHeightMeters=V;})]]
            ] ];
        Host->AddOverlayWidget(Panel.ToSharedRef());
    }
    /** 读取或写入当前笔刷独立的力度。 */
    double& CurrentStrength()
    {
        if (Kind==EBrushKind::Smooth) return SmoothStrength;
        if (Kind==EBrushKind::Flatten) return FlattenStrength;
        return Strength;
    }
    /** 离开模式时恢复远景并收回视口面板。 */
    virtual void Exit() override
    {
        Finish(false);
        RestoreFarTiles();
        if (auto Host = PanelHost.Pin(); Host && Panel) Host->RemoveOverlayWidget(Panel.ToSharedRef());
        if (auto Host = PanelHost.Pin(); Host && Outline) Host->RemoveOverlayWidget(Outline.ToSharedRef());
        Outline.Reset();
        Panel.Reset();
        FEdMode::Exit();
    }
    /** 获取左键开始、结束、取消和半径调整事件。 */
    virtual bool InputKey(FEditorViewportClient* Client, FViewport* View, FKey Key, EInputEvent Event) override
    {
        if (Key == EKeys::Escape && Active) { Finish(false); return true; }
        if (Event == IE_Pressed && (Key == EKeys::LeftBracket || Key == EKeys::RightBracket))
        {
            Radius = FMath::Clamp(Radius * (Key == EKeys::RightBracket ? 1.25 : 0.8), 100.0, 50000.0);
            return true;
        }
        if (Key != EKeys::LeftMouseButton) return false;
        if (Event == IE_Released && Active == View) { Finish(true); Client->Invalidate(); return true; }
        if (Event != IE_Pressed || Active || Client->IsAltPressed() || View->KeyState(EKeys::RightMouseButton) || View->KeyState(EKeys::MiddleMouseButton)) return false;
        PendingHover.Reset();
        Collect(Client->GetWorld());
        Active = View;
        Move(Client, View, View->GetMouseX(), View->GetMouseY());
        FlushPreviews(Client);
        return true;
    }
    /** 在拖动视口内按实际光标位置采样。 */
    virtual bool MouseMove(FEditorViewportClient* Client, FViewport* View, int32 X, int32 Y) override
    {
        if (!Active)
        {
            HoverView = View;
            PendingHover = FIntPoint(X,Y);
            return false;
        }
        if (Active != View) return false;
        Move(Client, View, X, Y);
        FlushPreviews(Client);
        return true;
    }
    /** 鼠标离开视口后清理悬停圆环。 */
    virtual bool MouseLeave(FEditorViewportClient* Client, FViewport* View) override
    {
        if (!Active && HoverView == View) { HoverView = nullptr; SuspendHover(); }
        return false;
    }
    /** 捕获鼠标时沿用同一条笔画。 */
    virtual bool CapturedMouseMove(FEditorViewportClient* Client, FViewport* View, int32 X, int32 Y) override
    {
        if (!Active) { SuspendHover(); return false; }
        return MouseMove(Client, View, X, Y);
    }

    /** 相机导航和离开视口时停止悬停拾取。 */
    void SuspendHover()
    {
        PendingHover.Reset();
        Cursor.Reset();
        if (Outline && !Outline->Points.IsEmpty())
        {
            Outline->Points.Reset();
            Outline->Invalidate(EInvalidateWidgetReason::Paint);
        }
    }

    /** 从已加载的物理场景拾取可见地形，未命中时隐藏笔刷圈。 */
    void RefreshHover(FEditorViewportClient* Client, FViewport* View, FIntPoint Pixel)
    {
        FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(View, Client->GetScene(), Client->EngineShowFlags));
        const FSceneView* Scene = Client->CalcSceneView(&Family);
        if (!Scene) { SuspendHover(); return; }
        const FViewportCursorLocation Ray(Scene,Client,Pixel.X,Pixel.Y);
        TArray<FHitResult> Hits;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(ContinentBrushHover),true);
        Client->GetWorld()->LineTraceMultiByObjectType(Hits,Ray.GetOrigin(),Ray.GetOrigin()+Ray.GetDirection()*10000000.0,
            FCollisionObjectQueryParams::AllObjects,Params);
        Cursor.Reset();
        for (const auto& Hit : Hits)
        {
            AActor* Actor=Hit.GetActor();
            if (Actor && (Actor->IsA<UE::MeshPartition::APreviewSection>() || Actor->IsA<AWorldPartitionHLOD>() ||
                Cast<UMeshProviderModifier>(Actor->GetRootComponent())))
            { Cursor=Hit.ImpactPoint; break; }
        }
        UpdateOutline(Client,Pixel.X,Pixel.Y);
    }
    /** 输入捕获中断时收回预览，避免笔画悬挂。 */
    virtual void Tick(FEditorViewportClient* Client, float Delta) override
    {
        FEdMode::Tick(Client, Delta);
        if (!Active)
        {
            FViewport* View = Client->Viewport;
            if (!View || View != HoverView) return;
            if (Client->IsMovingCamera() || Client->IsAltPressed() || View->KeyState(EKeys::RightMouseButton) || View->KeyState(EKeys::MiddleMouseButton))
            { SuspendHover(); return; }
            const double Now = FPlatformTime::Seconds();
            if (PendingHover && Now >= NextHover)
            {
                const FIntPoint Pixel = *PendingHover;
                PendingHover.Reset();
                NextHover = Now + 0.03;
                RefreshHover(Client, View, Pixel);
            }
            return;
        }
        if (Active != Client->Viewport) return;
        if (!Active->KeyState(EKeys::LeftMouseButton)) { Finish(true); return; }
        Client->RequestRealTimeFrames(2);
        if (!Cursor) return;
        HoldTime += FMath::Min(Delta, 0.20f);
        if (HoldTime >= 0.05)
        {
            const double Rate=HoldTime/0.20;
            HoldTime = 0.00;
            Paint(*Cursor, Strength * (Client->IsShiftPressed() ? -100.0 : 100.0), Rate);
            FlushPreviews(Client);
        }
    }
    /** 笔刷模式隐藏变换控件，左键可直接落笔。 */
    virtual bool UsesTransformWidget() const override { return false; }
};

#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/ContinentBrushSeamTest.inl"
#endif

/** 按明确列出的基底名称同步旧笔画，或只读核对独立远景全部顶面顶点。 */
void ProcessSavedTiles(const TArray<FString>& Names, bool bVerify, bool bCompact = false)
{
    UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!World || !World->GetWorldPartition() || Names.IsEmpty()) return;
    const FScopedTransaction Transaction(NSLOCTEXT("ContinentBrush","Repair","同步已保存地形的远景"), !bVerify);
    FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(World->GetWorldPartition(), [&](const FWorldPartitionActorDescInstance* Desc)
    {
        const FString Name = Desc->GetActorLabel().ToString();
        if (!Names.Contains(Name)) return true;
        FWorldPartitionReference Ref(Desc->GetContainerInstance(),Desc->GetGuid());
        AActor* Actor = Ref.GetActor();
        auto* Source = Actor ? Cast<UMeshProviderModifier>(Actor->GetRootComponent()) : nullptr;
        if (!Source || !Source->GetMesh()) return true;
        if (!bVerify) ContinentProxy::Update(Source,nullptr,*Source->GetMesh(),bCompact);
        else for (auto* Part : ContinentProxy::Find(Source))
        {
            if (!ContinentProxy::IsDedicated(Source->ComputeBounds()[0],Part->Bounds.GetBox())) continue;
            const auto* Mesh = Part->GetStaticMesh()->GetMeshDescription(0);
            if (!Mesh) continue;
            // 依据水平格点找到顶面，按最高顶点排除边裙，实测垂直误差。
            TMap<FIntPoint,double> Surface;
            const auto Key = [](FVector V) { return FIntPoint(FMath::RoundToInt(V.X),FMath::RoundToInt(V.Y)); };
            auto Positions = FStaticMeshConstAttributes(*Mesh).GetVertexPositions();
            for (auto Id : Mesh->Vertices().GetElementIDs())
            {
                FVector V = Part->GetComponentTransform().TransformPosition(FVector(Positions[Id]));
                double& Height = Surface.FindOrAdd(Key(V),-DBL_MAX);
                Height = FMath::Max(Height,V.Z);
            }
            int32 Missing = 0;
            double Gap = 0;
            for (int32 Id : Source->GetMesh()->VertexIndicesItr())
            {
                const FVector V = Source->GetComponentTransform().TransformPosition(Source->GetMesh()->GetVertex(Id));
                if (const double* H = Surface.Find(Key(V))) Gap = FMath::Max(Gap,FMath::Abs(*H - V.Z));
                else ++Missing;
            }
            UE_LOG(LogTemp,Display,TEXT("BrushProxyVerify %s vertices=%d missing=%d maxHeightErrorMeters=%.8f"),*Name,Source->GetMesh()->VertexCount(),Missing, Gap/100.0);
        }
        return true;
    });
}
/** 同步使用旧版笔刷保存的指定区块。 */
FAutoConsoleCommand RepairSaved(TEXT("Continent.Brush.SyncSaved"),TEXT("按基底名称更新对应远景"),FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Names){ ProcessSavedTiles(Names,false); }));
/** 批量重建指定大陆远景，细密岛岸和网格边缘保留原精度。 */
FAutoConsoleCommand CompactSaved(TEXT("Continent.Brush.CompactFar"),TEXT("重建统一地形分块远景"),FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Names){ ProcessSavedTiles(Names,false,true); }));
/** 从当前加载的源和远景读取世界坐标供复查。 */
FAutoConsoleCommand VerifySaved(TEXT("Continent.Brush.VerifySaved"),TEXT("核对独立远景与基底"),FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Names){ ProcessSavedTiles(Names,true); }));

/** 注册模式选择器入口。 */
class FContinentBrushModule final : public IModuleInterface
{
    /** 启用中文笔刷模式。 */
    virtual void StartupModule() override
    {
        FEditorModeRegistry::Get().RegisterMode<FContinentBrushMode>(TEXT("EM_ContinentTerrainBrush"),
            NSLOCTEXT("ContinentBrush", "Mode", "跨区块地形笔刷"), FSlateIcon(), true);
    }
    /** 卸载时移除模式。 */
    virtual void ShutdownModule() override
    { FEditorModeRegistry::Get().UnregisterMode(TEXT("EM_ContinentTerrainBrush")); }
};
}
IMPLEMENT_MODULE(FContinentBrushModule, ContinentTerrainBrush)
