#pragma once
#include "CoreMinimal.h"
#include "LxRoadSidewalkSettings.h"
#include "LxRoadLampsComponent.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedActor.h"
#include "Components/ActorComponent.h"
#include "LxPolylineRoadActor.generated.h"

class UProceduralMeshComponent;
class ULxGeneratedMeshRenderComponent;
class UMaterialInterface;
namespace LxPolylineRoad { struct FGround; }

/** 每块道路铺装草地排除区的独立标识，随预览销毁，不写入关卡。 */
UCLASS(Transient)
class ULxRoadGrassRegion : public UObject
{
 GENERATED_BODY()
};

/** 红色折线控制点的编辑器可视化载体。 */
UCLASS(meta=(DisplayName="折线道路手柄"))
class COASTALROAD_API ULxPolylineRoadHandleComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 /** 手柄不参与运行时更新与烹饪。 */
 ULxPolylineRoadHandleComponent();
};

/** 以可编辑折线生成道路；通过平面并集合并急弯及同类路口的重叠区域。 */
UCLASS(BlueprintType, Blueprintable, PrioritizeCategories=("折线道路|中心线","折线道路|路面","折线道路|人行道","折线道路|路缘石","折线道路|自动连接"), HideCategories=(Replication,Networking,Input,Actor,LOD,HLOD),
 meta=(DisplayName="连续砂岩道路", LxAssemblyGenerator="true", LxGeneratorVersion="3", LxPolylineHandles="PointsMeters"))
class COASTALROAD_API ALxPolylineRoadActor : public ALxGeneratedActor
{
 GENERATED_BODY()
public:
 /** 创建可复用网格、正式渲染缓存及编辑手柄。 */
 ALxPolylineRoadActor();
 /** 控制点包含首尾；增减只影响末端，新增点沿末段延伸。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|中心线", meta=(DisplayName="控制点数量（含首尾）", ClampMin="2", ClampMax="128"))
 int32 PointCount=3;
 /** 局部米制坐标，支持三轴拖动；原始折线与平滑后的路面分开保存。 */
 UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadWrite, Category="折线道路|中心线", meta=(DisplayName="控制点位置（米）", LxUnits="m", LxPolylineHandles="true"))
 TArray<FVector> PointsMeters={FVector(0,0,0),FVector(12,0,0),FVector(12,12,0)};
 /** 新增控制点的默认延伸距离。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|中心线", meta=(DisplayName="新增点间距", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.01"))
 float NewPointSpacing=6.00f;
 /** 从拐点沿两侧裁切的距离；零保留硬拐角，非零用相切二次曲线过渡。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|中心线", meta=(DisplayName="转角圆滑距离", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.00"))
 float CornerSmoothing=3.00f;
 /** 路面中心线两侧的总通行宽度，不包含路缘石。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路面", meta=(DisplayName="路面宽度", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.10"))
 float RoadWidth=6.00f;
 /** 默认沿地形铺设，竖向移动整路或控制点后按控制点标高放坡。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路地形", meta=(DisplayName="沿地形铺设", ToolTip="默认贴合地形或带“道路地面”标签的静态网格体。竖向移动整路或修改控制点 Z 后，相应路段按控制点标高平顺过渡，路基继续接地。"))
 bool bFollowTerrain=false;
 /** 自然贴地段沿道路方向平滑地形标高的半径，零表示采用原始地形。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路地形", meta=(DisplayName="地形起伏平滑距离", Units="m", ClampMin="0.00", EditCondition="bFollowTerrain", MinFractionalDigits="2", MaxFractionalDigits="2"))
 float TerrainSmoothingDistance=4.00f;
 /** 在有两端岸地的峡谷或原生河流上生成悬空桥面及落地桥台。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路地形", meta=(DisplayName="自动架桥", EditCondition="bFollowTerrain", EditConditionHides))
 bool bAutoBridge=true;
 /** 普通峡谷需要达到的全幅地形落差，河流采用独立的跨岸判断。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路地形", meta=(DisplayName="峡谷识别深度", Units="m", ClampMin="0.10", EditCondition="bFollowTerrain && bAutoBridge", EditConditionHides, MinFractionalDigits="2", MaxFractionalDigits="2"))
 float BridgeMinDepth=3.00f;
 /** 两岸之间允许生成悬空结构的最短水平路径长度。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="道路地形", meta=(DisplayName="最小桥跨", Units="m", ClampMin="1.00", EditCondition="bFollowTerrain && bAutoBridge", EditConditionHides, MinFractionalDigits="2", MaxFractionalDigits="2"))
 float BridgeMinLength=4.00f;
 /** 路面向下的实体厚度。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路面", meta=(DisplayName="路基厚度", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.01"))
 float RoadDepth=0.20f;
 /** 合并后的道路外边界向外生成路缘石。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路缘石", meta=(DisplayName="生成路缘石"))
 bool bGenerateCurb=true;
 /** 路缘石横向宽度。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路缘石", meta=(DisplayName="路缘石宽度", EditCondition="bGenerateCurb", EditConditionHides, Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.01"))
 float CurbWidth=0.24f;
 /** 路缘石高出路面的距离。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路缘石", meta=(DisplayName="路缘石高度", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.01"))
 float CurbHeight=0.15f;
 /** 未连接的首尾默认敞开；启用后在端面也生成路缘石。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路缘石", meta=(DisplayName="封闭首尾路缘石", EditCondition="bGenerateCurb", EditConditionHides))
 bool bCapEnds=false;
 /** 仅与其他折线道路连接，不改变原始控制点。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|自动连接", meta=(DisplayName="连接同类道路"))
 bool bAutoConnect=true;
 /** 端点到另一条道路边缘的最大间隙；重叠路面也自动合并。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|自动连接", meta=(DisplayName="连接距离", EditCondition="bAutoConnect", EditConditionHides, Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.00"))
 float ConnectDistance=1.00f;
 /** 高差超过该值的道路不参与同一地面路口。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|自动连接", meta=(DisplayName="最大连接高差", EditCondition="bAutoConnect", EditConditionHides, Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.00"))
 float ConnectHeight=0.30f;
 /** 连接夹角沿两侧边界的圆弧切点距离；零保留硬角，双方取较大值并限制到邻边长度。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|自动连接", meta=(DisplayName="连接处圆角距离", EditCondition="bAutoConnect", EditConditionHides, ToolTip="向连接夹角空隙扩展路面，路缘石沿圆弧外移；连接双方取较大值。", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.00"))
 float JunctionSmoothing=1.50f;
 /** 正式网格生成行走碰撞，编辑期间暂停。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|碰撞", meta=(DisplayName="启用碰撞"))
 bool bEnableCollision=true;
 /** 控制人行道两侧净宽，左右方向以中心线起点朝向终点为准。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|人行道", meta=(DisplayName="人行道", ShowOnlyInnerProperties))
 FLxRoadSidewalkSettings Sidewalk;
 /** 按道路实际长度和行进方向设置晶石路灯。 */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="折线道路|路灯",meta=(DisplayName="路灯设置",ShowOnlyInnerProperties))
 FLxRoadLampSettings LampSettings;
 /** 灯柱共用实例网格，光源随保存的点位恢复。 */
 UPROPERTY(VisibleAnywhere,AdvancedDisplay,Category="折线道路|组件",meta=(DisplayName="沿路晶灯"))
 TObjectPtr<ULxRoadLampsComponent> LampInstances;
 /** 人行道铺装材质，留空沿用当前路面材质。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|人行道", meta=(DisplayName="人行道铺装材质", ToolTip="留空沿用路面材质。"))
 TObjectPtr<UMaterialInterface> SidewalkMaterial;
 /** 路面材质使用世界米制平铺坐标。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路面", meta=(DisplayName="路面材质"))
 TObjectPtr<UMaterialInterface> RoadMaterial;
 /** 路缘石材质。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线道路|路缘石", meta=(DisplayName="路缘石材质", EditCondition="bGenerateCurb", EditConditionHides))
 TObjectPtr<UMaterialInterface> CurbMaterial;
 /** 编辑器显示无法生成的输入原因。 */
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="折线道路|诊断", meta=(DisplayName="生成说明"))
 FString GenerationDiagnostic;
 /** 手柄载体，使用稳定组件路径支持撤销及构造重跑。 */
 UPROPERTY(VisibleAnywhere, AdvancedDisplay, Category="折线道路|组件", meta=(DisplayName="中心线手柄"))
 TObjectPtr<ULxPolylineRoadHandleComponent> Handles;
 /** 持久化程序化源，预览直接复用该组件。 */
 UPROPERTY(VisibleAnywhere, AdvancedDisplay, Category="折线道路|组件", meta=(DisplayName="道路网格"))
 TObjectPtr<UProceduralMeshComponent> RoadMesh;
 /** 保存和进入游戏前完成的正式渲染网格。 */
 UPROPERTY(VisibleAnywhere, AdvancedDisplay, Category="折线道路|组件", meta=(DisplayName="优化渲染网格"))
 TObjectPtr<ULxGeneratedMeshRenderComponent> OptimizedMesh;
 /** 更新受影响的相连道路，同时恢复已经移开的旧邻路。 */
 UFUNCTION(BlueprintCallable, CallInEditor, Category="道路路径", meta=(DisplayName="重建折线道路"))
 void RebuildRoad();
 /** 取控制点在地形上的实际世界位置，用于红色手柄。 */
 FVector GetRoadHandleLocation(int32 Index) const;
 /** 设置控制点数量并仅从末端增减。 */
 UFUNCTION(BlueprintCallable, Category="折线道路", meta=(DisplayName="设置控制点数量"))
 void SetPointCount(int32 Count);
 /** 设置局部米制位置，包含高度。 */
 UFUNCTION(BlueprintCallable, Category="折线道路", meta=(DisplayName="设置控制点位置"))
 void SetPointPosition(int32 Index,FVector PositionMeters);
 /** 规范数量和米制精度，供构造及组合参数回写复用。 */
 virtual void NormalizeParameters();
 /** 蓝图构造入口更新当前路网。 */
 virtual void OnConstruction(const FTransform& Transform) override;
 /** 删除后恢复邻路的完整边界。 */
 virtual void Destroyed() override;
#if WITH_EDITOR
 /** 放置工具完成临时投影后，在下一次求解时采用正式落点作为整体升降的零位。 */
 void FinishTerrainPlacement();
 /** 捕获单点编辑所需的位置与标高基准，避开网格和碰撞的事务序列化。 */
 TUniquePtr<class FChange> CaptureTerrainHandleChange(int32 Index) const;
 friend class FLxTerrainHandleChange;
 /** 完成手柄编辑，经标准属性通知运行蓝图构造。 */
 void CommitTerrainHandle();
 /** 实时显示当前路线，末尾可附带尚未确认的鼠标落点。 */
 void UpdateLiveRoad(const FVector* HoverMeters=nullptr,int32 ChangedPoint=INDEX_NONE);
 /** 撤下交互铺面并恢复正式道路的编辑器可见性。 */
 void EndLiveRoad();
 /** 拖动时更新控制点与红线，结束事务时再求解贴地路网。 */
 void MoveTerrainHandle(int32 Index,const FVector& PositionMeters);
 /** 连续拖动不拆卸组件渲染状态。 */
 virtual void PreEditChange(FProperty* Property) override;
 /** 属性输入合并到轻量预览，完整修改保留蓝图构造。 */
 virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
 /** 平移期间更新连接，停止后提交最终预览。 */
 virtual void PostEditMove(bool bFinished) override;
 /** 撤销后恢复旧邻接边界。 */
 virtual void PostEditUndo() override;
#endif
protected:
 /** 道路子类复用实际采样折线生成堤身等附属结构；空路径用于清理失效预览。 */
 virtual void RebuildRoadFoundation(const TArray<FVector>& WorldPath) {}
private:
 /** 已放置道路加载后恢复草地避让。 */
 virtual void PostRegisterAllComponents() override;
 /** 卸载道路时释放草地排除区域。 */
 virtual void PostUnregisterAllComponents() override;
 /** 用瞬态对象为每个引擎排除盒提供唯一标识。 */
 UPROPERTY(Transient, DuplicateTransient)
 TArray<TObjectPtr<UObject>> GrassOwners;
 /** 缓存当前排除盒以跳过相同轮廓的刷新。 */
 TArray<FBox> GrassBoxes;
 /** 仅更新发生变化的地形草排除盒。 */
 void ApplyGrassBoxes(const TArray<FBox>& Boxes);
 /** 保存本地几何与邻接输入；未改变时不重新写网格分区。 */
 UPROPERTY()
 TArray<uint8> GeometryInputs;
 /** 独立记录路网人行道宽度，调整净宽时复用预览路面和路缘石分区。 */
 UPROPERTY()
 TArray<uint8> SidewalkInputs;
 /** 该实例初次贴地时的世界原点标高（厘米）；用于区分放置高度与后续整路升降。 */
 UPROPERTY()
 double TerrainOriginZ=TNumericLimits<double>::Lowest();
 /** 已调高控制点的地面基准（世界厘米），随正式设计保存，水平挪动点位时保持标高。 */
 UPROPERTY()
 TMap<int32,double> LockedGroundHeights;
 /** 求解中心线、手柄和山路设计标高，供预览、加载与正式几何共用。 */
 TArray<FVector> BuildWorldPath(LxPolylineRoad::FGround& Ground,TArray<FIntPoint>* OutBridgeSpans=nullptr,TArray<int32>* OutStations=nullptr);
 /** 自动桥跨内控制点的基准高度，首次拖动时作为正式标高的起点。 */
 TMap<int32,double> AutoBridgeBases;
 /** 正式提交后的草地避让盒及手柄，加载时恢复，无需再采样整条地形和桥跨。 */
 UPROPERTY()
 TArray<FBox> SavedGrassBoxes;
 /** 正式控制点世界坐标，仅用于恢复编辑手柄。 */
 UPROPERTY()
 TArray<FVector> SavedHandles;
 /** 正式避让盒所对应的世界变换；移动或复制到另一位置需重新求解。 */
 UPROPERTY()
 FTransform SavedGrassTransform;
 /** 旧关卡缺少正式布局时只安排一次迁移，避免重复注册期间再次排队。 */
 bool bRequestedLayoutMigration=false;
 /** 手柄提交期间保留当前草地排除盒，由本次路网求解统一更新。 */
 bool bCommittingHandle=false;
#if WITH_EDITOR
 /** 最近一次完整中心线及控制点桩号，为下一次拖动提供未编辑段基准。 */
 TArray<FVector> PreviewBaseline;
 /** 基准中心线上各有效控制点的采样下标。 */
 TArray<int32> PreviewStations;
 /** 仅提交指定区间的轻量网格，Offset 为窗口内首个控制点的全路下标。 */
 void SubmitLiveSpans(const TArray<FVector>& Path,const TArray<int32>& Stations,int32 Offset,int32 Count,int32 FirstSpan,int32 LastSpan);
 /** 每个控制点区间复用一个临时铺面组件。 */
 TArray<TWeakObjectPtr<class ULxCompactProceduralMeshComponent>> LiveSections;
 /** 每段的实际采样点及两端切线邻点，用于识别需要刷新的区间。 */
 TArray<TArray<FVector>> LivePaths;
#endif
 /** 上次求解的贴地手柄；仅用于编辑预览，不写入正式资产。 */
 TArray<FVector> TerrainHandles;
 /** 上次路面和路缘石底部对应的地面高度，用于识别地形编辑。 */
 TMap<FVector2D,double> BaseTerrainSamples;
 /** 人行道独立记录地面采样，便于只更新步道分区。 */
 TMap<FVector2D,double> WalkTerrainSamples;
 /** 本轮求解前的邻路，用于移走或删除后的恢复。 */
 UPROPERTY()
 TArray<TWeakObjectPtr<ALxPolylineRoadActor>> PreviousNeighbors;
 /** 更新当前与旧连通组；删除时从输入中排除自身。 */
 void RefreshNetwork(bool bRemoving=false);
};
