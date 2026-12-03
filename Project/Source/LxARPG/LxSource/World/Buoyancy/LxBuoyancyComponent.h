#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxBuoyancyComponent.generated.h"

class AActor;
class UPrimitiveComponent;

/** 用球形体积近似局部排水量，坐标相对于物理组件，单位为米。 */
USTRUCT(BlueprintType, meta=(DisplayName="浮力点"))
struct LXARPG_API FLxBuoyancyPoint
{
    GENERATED_BODY()

    /** 浮体中心相对于物理组件的位置。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="局部位置（米）", Units="m", Delta="0.01"))
    FVector PositionMeters = FVector::ZeroVector;

    /** 球形浮体半径，决定可提供的最大排水量。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="半径（米）", Units="m", ClampMin="0.01", ClampMax="100.00", Delta="0.01"))
    float RadiusMeters = 0.50f;
};

/** 首次接触水面或完全离水时通知蓝图。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxBuoyancyWaterChanged, bool, bInWater);

/** 复用程序化海洋的多点浮力；仅在游戏物理模拟中施力，不修改物体位置。 */
UCLASS(ClassGroup=(Physics), BlueprintType, meta=(BlueprintSpawnableComponent, DisplayName="通用浮力"),
    HideCategories=(Replication, Cooking, AssetUserData, Navigation, Tags, ComponentTick, Activation))
class LXARPG_API ULxBuoyancyComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    /** 默认在物理步前更新，关闭编辑器视口中的施力。 */
    ULxBuoyancyComponent();
    /** 绑定物理根组件并缓存海洋对象。 */
    virtual void BeginPlay() override;
    /** 计算各浮力点的排水体积、阻尼及水中阻力。 */
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
#if WITH_EDITOR
    /** 编辑时规范米制参数到两位小数。 */
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
    /** 设置实际承受力的组件，空值时使用所属 Actor 的物理根组件。 */
    UFUNCTION(BlueprintCallable, Category="浮力", meta=(DisplayName="设置浮力物理组件"))
    void SetPhysicsBody(UPrimitiveComponent* Body);
    /** 切换水体，空值时自动寻找当前世界的程序化海洋。 */
    UFUNCTION(BlueprintCallable, Category="浮力", meta=(DisplayName="设置浮力海洋"))
    void SetOcean(AActor* Ocean);
    /** 启停施力，保留物体当前物理状态。 */
    UFUNCTION(BlueprintCallable, Category="浮力", meta=(DisplayName="启用浮力"))
    void SetBuoyancyEnabled(bool bEnabled);
    /** 返回球体在水平水面下的体积，单位立方米。 */
    static double SubmergedSphereVolume(double RadiusMeters, double ImmersionDepthMeters);

    /** 是否计算浮力。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="浮力", meta=(DisplayName="启用浮力"))
    bool bBuoyancyEnabled = true;
    /** 可选指定海洋；未指定时自动缓存并查询场景海洋。 */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="浮力", meta=(DisplayName="指定海洋"))
    TObjectPtr<AActor> OceanOverride;
    /** 每个点代表一部分排水体积，不要重复叠加同一体积。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="浮力点", TitleProperty="PositionMeters"))
    TArray<FLxBuoyancyPoint> Points;
    /** 水密度，海水通常略高于淡水。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="水密度（千克每立方米）", ClampMin="1.00", ClampMax="2000.00", Delta="0.01"))
    float WaterDensity = 1025.00f;
    /** 相对于临界阻尼的比例，抑制落水后的上下振荡。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="升降阻尼比", ClampMin="0.00", ClampMax="2.00", Delta="0.01"))
    float DampingRatio = 0.80f;
    /** 随浸水比例增强的水平速度衰减率。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="水平水阻力", ClampMin="0.00", ClampMax="10.00", Delta="0.01"))
    float HorizontalDrag = 0.45f;
    /** 水中角速度衰减率，抑制无休止的摇晃。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="转动水阻力", ClampMin="0.00", ClampMax="10.00", Delta="0.01"))
    float AngularDrag = 0.60f;
    /** 仅用于调试观察有效浮力点，不参与打包资源。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="浮力", meta=(DisplayName="显示浮力点"))
    bool bDrawDebugPoints = false;
    /** 当前浸水体积占配置浮体总体积的比例。 */
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="浮力|状态", meta=(DisplayName="浸水比例"))
    float SubmergedRatio = 0.00f;
    /** 当前至少有一个浮力点接触水面。 */
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="浮力|状态", meta=(DisplayName="正在水中"))
    bool bIsInWater = false;
    /** 蓝图可以接收进出水事件，播放声音或浪花。 */
    UPROPERTY(BlueprintAssignable, Category="浮力|事件", meta=(DisplayName="进出水状态变化"))
    FLxBuoyancyWaterChanged OnWaterStateChanged;
private:
    /** 规范编辑参数；运行时计算保留完整浮点精度。 */
    void SanitizeSettings();
    /** 刷新海洋弱引用，并保证海浪时钟先于浮力更新。 */
    void RefreshOceans();
    /** 更新进出水状态并在变化时广播。 */
    void UpdateWaterState(bool bWet);
    /** 承受浮力的物理组件，默认是 Actor 根组件。 */
    TWeakObjectPtr<UPrimitiveComponent> PhysicsBody;
    /** 缓存水体避免每个浮力点遍历场景。 */
    TArray<TWeakObjectPtr<AActor>> Oceans;
    /** 自动发现流送水体的剩余时间，单位秒。 */
    float RefreshSeconds = 0.00f;
};
