#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxSource/Model/Interaction/Logic/LxTriggerMechanismInteractionComponent.h"
#include "LxHingedWindow.generated.h"

class UStaticMeshComponent;
class ULxInteractableComponent;
class ULxMechanismOperationComponent;

/** 使用固定网格与共享机关状态的可开启窗户。 */
UCLASS(Blueprintable, meta=(DisplayName="可开启木窗"))
class LXARPG_API ALxHingedWindow : public AActor
{
    GENERATED_BODY()
public:
    /** 初始化窗框、窗扇、交互和转轴。 */
    ALxHingedWindow();
    /** 原独立门窗与建筑组件共用的扇面距离判定。 */
    static bool IsLeafInReach(const UStaticMeshComponent* Leaf, const FVector& Position);
    /** 按活动扇当前朝向和缩放，核对角色中心到扇面的距离。 */
    bool IsWithinLeafRange(const FVector& Position) const;
protected:
    /** 在组件启动前载入交互树，避开模块注册阶段。 */
    virtual void PostInitializeComponents() override;
    /** 订阅状态变化并恢复窗扇位置。 */
    virtual void BeginPlay() override;
private:
    /** 按机关状态旋转窗扇。 */
    void ApplyState(ELxMechanismState State);
    /** 从已恢复或复制的机关状态同步窗扇。 */
    void Synchronize();
    /** 玩家交互与机关存档入口。 */
    UPROPERTY() TObjectPtr<ULxInteractableComponent> Interaction;
    /** 窗扇的活动铰链。 */
    UPROPERTY() TObjectPtr<USceneComponent> Hinge;
    /** 保留各实例的窗扇网格和相对铰链的偏移，供关卡重载与运行时复制。 */
    UPROPERTY() TObjectPtr<UStaticMeshComponent> WindowLeaf;
    /** 复用的旋转动画组件。 */
    UPROPERTY() TObjectPtr<ULxMechanismOperationComponent> Operation;
};
