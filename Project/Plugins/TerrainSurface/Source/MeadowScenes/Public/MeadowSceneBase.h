#pragma once
#include "MeadowRegion.h"
#include "LocalRenderManager.h"
#include "MeadowSceneBase.generated.h"

class UInstancedStaticMeshComponent;
struct FMeadowScatter;

/** 四种草坡景观的共用父类。沿用区域的贴地、生成、撤销和排草，集中管理实例的远近渲染开关。 */
UCLASS(Abstract,BlueprintType,meta=(DisplayName="实例景观基类"),HideCategories=(Actor,Input,Rendering,Replication,Networking,Collision,Physics,HLOD,DataLayers,LevelInstance,ActorTick,Tick,Navigation,LOD,Cooking,AssetUserData,WorldPartition,Streaming,Activation))
class MEADOWSCENES_API AMeadowSceneBase : public AMeadowRegion, public ILocalRenderPolicy
{
    GENERATED_BODY()
public:
#if WITH_EDITOR
    /** 仅由具体子类提交点位，共用采样环境负责网格解析、占地避让和贴地。 */
    virtual void BuildLayout(FMeadowScatter& Layout) const PURE_VIRTUAL(AMeadowSceneBase::BuildLayout,);
#endif
    /** 世界位置偏移停用距离，相对于区域内生成网格的联合边界，以米计。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="距离优化",meta=(DisplayName="材质偏移关闭距离（米）",ClampMin="0.00",ForceUnits="m")) float WpoDistanceMeters=60.00f;
    /** 阴影停用距离，相对于生成网格的联合边界，以米计。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="距离优化",meta=(DisplayName="投影关闭距离（米）",ClampMin="0.00",ForceUnits="m")) float ShadowDistanceMeters=120.00f;
    /** 向管理器提交全部实例边界及最远分档距离。 */ void RegisterRenderRange();
    /** 返回当前由此区域的 PCG 组件持有的有效实例组件数。 */
    UFUNCTION(BlueprintPure,Category="景观",meta=(DisplayName="读取受管网格组件数")) int32 ManagedMeshCount() const;
protected:
    /** 游戏开始后建立受管组件快照并开始低频距离更新。 */
    virtual void BeginPlay() override;
    /** 离开世界时释放计时器和渲染状态。 */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    /** 单个受管组件的原始渲染选项，只在游戏内存中保存。 */
    struct FRenderState
    {
        /** PCG 所有的实例组件。 */ TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
        /** 原始光栅材质偏移开关。 */ bool Wpo=false;
        /** 原始光追材质偏移开关。 */ bool RayWpo=false;
        /** 原始投影开关。 */ bool Shadow=false;
        /** 转档前的动态投影状态。 */ bool Dynamic=false;
        /** 转档前是否限制最低细节等级。 */ bool OverrideLOD=false;
        /** 原始最低细节等级。 */ int32 MinLOD=0;
        /** 模型可用的最后一级细节。 */ int32 LastLOD=0;
        /** 树根位置，使用区域局部坐标以适应世界原点移动。 */ TArray<FVector> Roots;
        /** 当前距离档，零为原始近景。 */ uint8 Tier=0;
    };
    /** 一个树冠分组的代理位置及真实投影来源。 */
    struct FShadeGroup
    {
        /** 各树有效冠幅的联合边界，区域局部坐标。 */ FBox Bounds=FBox(ForceInit);
        /** 每株树对应的受管组件序号。 */ TArray<int32> Sources;
        /** 正常投影时的实例变换。 */ FTransform Transform;
        /** 最近一次是否启用代理。 */ bool Active=false;
    };
    /** 临时投影组件，不参与碰撞、导航或保存。 */ UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ShadeProxies;
    /** 只在游戏期间保存的空间分组。 */ TArray<FShadeGroup> ShadeGroups;
    /** 从已保存树木收集冠幅并一次性建立共享低模实例。 */ void BuildShadeProxies();
    /** 只在精细投影档变化时更新对应代理的大小。 */ void UpdateShadeProxies();
    /** 上次收集的 PCG 实例组件和原始状态。 */ TArray<FRenderState> Meshes;
    /** 区域局部空间下的生成物联合边界。 */ FBox LocalBounds=FBox(ForceInit);
    /** 是否处于关闭材质偏移档。 */ bool WpoOff=false;
    /** 是否处于关闭阴影档。 */ bool ShadowOff=false;
    /** PCG 重新生成或清理后重新接管其有效组件。 */
    UFUNCTION() void RefreshManagedMeshes(UPCGComponent* Changed);
    /** 恢复该区域管理前的网格选项。 */
    void RestoreMeshes();
    /** 以最近本地角色到区域的距离切换渲染档次。 */
    virtual void ApplyLocalViews_Implementation(const TArray<FVector>& WorldViews) override;
};

/** 白桦林独立预设。 */
UCLASS(meta=(DisplayName="白桦林景观"))
class MEADOWSCENES_API AMeadowBirchGrove : public AMeadowSceneBase
{
    GENERATED_BODY()
public:
    /** 设置白桦林初始范围。 */ AMeadowBirchGrove();
    /** 林间草径半宽，单位为米。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="白桦林",meta=(DisplayName="通道半宽（米）",ClampMin="0.00",ForceUnits="m")) float PathHalfWidth=2.70f;
#if WITH_EDITOR
    /** 生成白桦、林下微地形和林缘菌环。 */ virtual void BuildLayout(FMeadowScatter& Layout) const override;
#endif
};
/** 坡地花田独立预设。 */
UCLASS(meta=(DisplayName="花带草坡景观"))
class MEADOWSCENES_API AMeadowFlowerField : public AMeadowSceneBase
{
    GENERATED_BODY()
public:
    /** 设置花田初始范围。 */ AMeadowFlowerField();
    /** 中央花带留白相对半宽。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="花田",meta=(DisplayName="花带留白比例",ClampMin="0.00",ClampMax="0.80")) float GapFraction=.10f;
#if WITH_EDITOR
    /** 生成花带和草皮。 */ virtual void BuildLayout(FMeadowScatter& Layout) const override;
#endif
};
/** 橡树苔石独立预设。 */
UCLASS(meta=(DisplayName="橡树苔石景观"))
class MEADOWSCENES_API AMeadowOakRocks : public AMeadowSceneBase
{
    GENERATED_BODY()
public:
    /** 设置树石组合初始范围。 */ AMeadowOakRocks();
    /** 允许在本区域放置的最大组合数。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="橡树苔石",meta=(DisplayName="组合数上限",ClampMin="1",ClampMax="24")) int32 GroupLimit=6;
#if WITH_EDITOR
    /** 生成主树、副树与苔岩组合。 */ virtual void BuildLayout(FMeadowScatter& Layout) const override;
#endif
};
/** 倒木菌环独立预设。 */
UCLASS(meta=(DisplayName="倒木菌环景观"))
class MEADOWSCENES_API AMeadowMushroomRing : public AMeadowSceneBase
{
    GENERATED_BODY()
public:
    /** 设置菌环初始范围。 */ AMeadowMushroomRing();
    /** 菌环长轴半径，单位为米。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="倒木菌环",meta=(DisplayName="菌环半径（米）",ClampMin="0.30",ForceUnits="m")) float RingRadius=1.55f;
#if WITH_EDITOR
    /** 在给定位置生成一个完整菌环，供独立区域和白桦林边缘复用。 */
    static void PlaceCluster(FMeadowScatter& S,double X,double Y,double Radius,float Details);
    /** 生成一组或多组倒木和蘑菇。 */ virtual void BuildLayout(FMeadowScatter& Layout) const override;
#endif
};

/** 调用当前景观子类的原生布局，不使用类型枚举选择算法。 */
UCLASS(BlueprintType,meta=(DisplayName="调用景观布局"))
class MEADOWSCENES_API UMeadowSceneDispatchSettings : public UPCGSettings
{
    GENERATED_BODY()
protected:
    /** 独立生成起点，无上游输入。 */ virtual TArray<FPCGPinProperties> InputPinProperties()const override{return {};}
    /** 提交带网格路径的点。 */ virtual TArray<FPCGPinProperties> OutputPinProperties()const override{return DefaultPointOutputPinProperties();}
    /** 创建调用子类的执行体。 */ virtual FPCGElementPtr CreateElement()const override;
#if WITH_EDITOR
    /** 图中的中文标题。 */ virtual FText GetDefaultNodeTitle()const override{return NSLOCTEXT("MeadowScenes","Dispatch","调用景观布局");}
#endif
};
