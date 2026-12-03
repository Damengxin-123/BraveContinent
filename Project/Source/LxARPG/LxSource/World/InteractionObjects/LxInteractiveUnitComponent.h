#pragma once
#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxInteractiveUnitComponent.generated.h"
class ULxTreasureChestInteractionComponent;
class USceneComponent;

/** 可交互单位的功能入口，复用现有交互树、库存、网络和存档模块。 */
UCLASS(Blueprintable, ClassGroup=(Interaction), meta=(BlueprintSpawnableComponent, DisplayName="交互功能组件"))
class LXARPG_API ULxInteractiveUnitComponent : public ULxInteractableComponent
{
    GENERATED_BODY()
public:
    /** 从本 Actor 的盒体、球体或胶囊体中选择交互范围；空列表使用带交互范围标签的组件。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互功能|范围", meta=(DisplayName="交互碰撞体", UseComponentPicker, AllowedClasses="/Script/Engine.ShapeComponent"))
    TArray<FComponentReference> InteractionVolumes;
    /** 重新绑定现有碰撞体，只配置查询响应，不修改位置、旋转或尺寸。 */
    UFUNCTION(BlueprintCallable, Category="交互功能|范围", meta=(DisplayName="刷新交互碰撞体绑定"))
    void RefreshInteractionRangeBindings();
    /** 为桶、篓和罐选择抬盖平移，关闭时按相反路径恢复。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|宝箱表现", meta=(DisplayName="使用罐式开启"))
    bool bUseJarOpening = false;
    /** 罐盖移动时先抬升的高度，最终仍落回口沿。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|宝箱表现", meta=(DisplayName="罐盖抬升高度（米）", Units="m", ClampMin="0.00", EditCondition="bUseJarOpening"))
    float JarLiftMeters = 0.05f;
    /** 箱式开盖表现：进度为零时关闭，为一时绕后侧轴心完全翻开。 */
    UFUNCTION(BlueprintCallable, Category="交互功能|宝箱表现", meta=(DisplayName="打开箱子"))
    void OpenBox(UPARAM(DisplayName="开启进度") float Progress);
    /** 罐式开盖表现：先抬升、再平移、最后落在半遮盖位置，不翻转盖子。 */
    UFUNCTION(BlueprintCallable, Category="交互功能|宝箱表现", meta=(DisplayName="打开罐子"))
    void OpenJar(UPARAM(DisplayName="开启进度") float Progress);
    /** 建立默认宝箱入口，具体库存继续由继承的功能配置管理。 */
    ULxInteractiveUnitComponent();
    /** 绑定业务状态，初始化可视部件。 */
    virtual void BeginPlay() override;
    /** 解除所有业务事件监听。 */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** 只在开合动画期间更新现有盖子组件。 */
    virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    /** 同步服务器确认的开盖目标。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    /** 交互范围半径；仅在边界转换为引擎厘米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|范围", meta=(DisplayName="交互半径（米）", Units="m", ClampMin="0.10"))
    float InteractionRadiusMeters = 2.50f;
    /** 要驱动的现有组件名称，不生成额外网格。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|宝箱表现", meta=(DisplayName="盖子组件名称"))
    FName LidComponentName = TEXT("盖子");
    /** 盖子在闭合时相对于箱体的偏移。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|宝箱表现", meta=(DisplayName="闭合位置（米）", Units="m"))
    FVector ClosedPositionMeters = FVector::ZeroVector;
    /** 盖子在打开时相对于箱体的偏移，圆形容器用于半遮盖平移。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|宝箱表现", meta=(DisplayName="开启位置（米）", Units="m"))
    FVector OpenPositionMeters = FVector::ZeroVector;
    /** 绕模型自身轴心的开启旋转。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|宝箱表现", meta=(DisplayName="开启旋转"))
    FRotator OpenRotation = FRotator(0.00f, 0.00f, -105.00f);
    /** 完整开合动画时长。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互功能|宝箱表现", meta=(DisplayName="开合时间（秒）", Units="s", ClampMin="0.01"))
    float OpenDurationSeconds = 1.00f;
    /** 重用现有盖子组件，按当前配置刷新关闭预览。 */
    UFUNCTION(BlueprintCallable, CallInEditor, Category="交互功能|宝箱表现", meta=(DisplayName="刷新宝箱外观"))
    void RefreshAppearance();
    /** 只读服务器确认的开盖状态。 */
    UFUNCTION(BlueprintPure, Category="交互功能|宝箱", meta=(DisplayName="宝箱是否开启"))
    bool IsChestOpen() const { return bOpenTarget; }
    /** 允许蓝图附加音效等表现，不在此再次发放物品。 */
    UFUNCTION(BlueprintImplementableEvent, Category="交互功能|事件", meta=(DisplayName="宝箱开合状态改变"))
    void OnChestOpenChanged(bool bOpened);
#if WITH_EDITOR
    /** 修改配置后更新现有预览部件。 */
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
private:
    /** 当前实际业务模块，换树后重新绑定而不持有旧库存。 */
    TWeakObjectPtr<ULxTreasureChestInteractionComponent> BoundChest;
    /** 当前盖子，仅引用已存在的场景组件。 */
    TWeakObjectPtr<USceneComponent> Lid;
    /** 当前表现插值，不作为库存或存档真值。 */
    float OpenAlpha = 0.00f;
    /** 服务器确认的表现目标，加入会话的客户端也会收到。 */
    UPROPERTY(ReplicatedUsing=OnRep_OpenTarget)
    bool bOpenTarget = false;
    /** 根据当前提供方的运行模块绑定状态通知。 */
    void RefreshFeatureBinding();
    /** 将业务状态映射为开盖目标，不修改奖励。 */
    void HandleChestState(ELxInteractionDataState State);
    /** 应用开合插值到盖子的位置和旋转。 */
    void ApplyLidPose();
    /** 处理开盖目标的网络复制。 */
    UFUNCTION()
    void OnRep_OpenTarget();
};
