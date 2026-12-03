#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxPlayerInteractionProbeComponent.generated.h"
class ULxInteractableComponent;
class USceneComponent;
class USphereComponent;
class ACharacter;

/** 玩家侧统一探测被动交互范围；目标对象不需要检测 Tick。 */
UCLASS(ClassGroup=(Interaction), meta=(BlueprintSpawnableComponent, DisplayName="玩家交互探测组件"))
class LXARPG_API ULxPlayerInteractionProbeComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    /** 为驾驶位或伙伴创建被动范围，跟随指定部件并保持以米为单位的世界半径。 */
    static USphereComponent* CreatePassiveRange(USceneComponent* Parent, float RadiusMeters);
    /** 以当前角色胶囊和被动范围即时复核，供主机提交交互前调用。 */
    static bool IsInPassiveRange(const USphereComponent* Range, const ACharacter* Character);
    /** 在移动更新后进行低频范围查询。 */
    ULxPlayerInteractionProbeComponent();
    /** 启动时应用探测间隔。 */
    virtual void BeginPlay() override;
    /** 查询当前角色胶囊覆盖的已登记交互形状。 */
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    /** 退出、销毁或离开会话时通知候选对象。 */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** 兼顾移动响应与静止玩家周围的动态范围变化。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互探测", meta=(DisplayName="探测间隔（秒）", Units="s", ClampMin="0.01"))
    float QueryIntervalSeconds = 0.05f;
private:
    /** 上一次确认的对象集合，用于合并多个范围和通知离开。 */
    TSet<TWeakObjectPtr<ULxInteractableComponent>> PreviousProviders;
    /** 向旧对象发送离开并清空弱引用。 */
    void ClearDetectedProviders();
};
