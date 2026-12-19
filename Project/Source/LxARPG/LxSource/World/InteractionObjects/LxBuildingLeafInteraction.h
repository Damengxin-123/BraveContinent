#pragma once

#include "CoreMinimal.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxBuildingLeafInteraction.generated.h"

/** 建筑内的一扇门窗，持有独立交互树，整栋楼共用旋转任务管理器。 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent, DisplayName="建筑门窗交互"),
    HideCategories=(Activation, Cooking, ComponentTick, Tags, AssetUserData, Navigation))
class LXARPG_API ULxBuildingLeafInteraction : public ULxInteractableComponent
{
    GENERATED_BODY()
public:
    /** 活动扇挂在独立铰链下，铰链的父组件为固定框。 */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="门窗", meta=(DisplayName="活动扇"))
    TObjectPtr<class UStaticMeshComponent> Leaf;

    /** 获取探测球跟随的固定框。 */
    USceneComponent* GetFrame() const;
protected:
    /** 初始化门窗交互范围和状态监听。 */
    virtual void BeginPlay() override;
private:
    /** 从当前交互树同步载入和复制后的机关状态。 */
    void Synchronize();
    /** 仅更新本扇的动画任务。 */
    void ApplyState(ELxMechanismState State);
};
