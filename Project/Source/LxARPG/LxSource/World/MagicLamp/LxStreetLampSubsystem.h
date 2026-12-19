#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxStreetLampSubsystem.generated.h"

/** 为随地图分区加载的单臂路灯实例接入世界时钟。 */
UCLASS(Transient, meta=(DisplayName="单臂路灯照明"))
class ULxStreetLampSubsystem final : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    /** 登记一个灯组并立即同步当前状态，供分区动态加载使用。 */
    void RegisterGroup(class ULxLampScheduleComponent* Group);
    /** 仅在游戏世界创建光源，不写入编辑器关卡。 */
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    /** 解除分区加载通知。 */
    virtual void Deinitialize() override;
private:
    /** 已连接的路灯组，弱引用不阻止地图分区卸载。 */
    TArray<TWeakObjectPtr<class ULxLampScheduleComponent>> Groups;
    /** 同一世界只订阅一次昼夜切换，旧世界清理时解除。 */
    TWeakObjectPtr<class ULxWorldInfoManager> Calendar;
    /** 批量驱动灯组渐变，不在灯具上进行日历轮询。 */
    void RefreshLighting();
    /** 查找当前分区内使用单臂晶灯材质的实例组。 */
    void ConnectLevel(ULevel* Level, UWorld* World);
};
