#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BCWardrobeMenu.generated.h"

class ULxMainMenuSubsystem;

/** 仅在选角状态变化时向现有展示角色同步衣装，不生成第二个玩家。 */
UCLASS(meta=(DisplayName="角色试衣预览"))
class UBCWardrobeMenu final : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    /** 只在含有本地菜单的客户端注册。 */
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

    /** 菜单结束时解除通知。 */
    virtual void Deinitialize() override;

private:
    /** 按当前只读存档刷新选择中的角色。 */
    void OnSelectionChanged();

    /** 不持有当前地图的引用，兼容主菜单的关卡旅行。 */
    TWeakObjectPtr<ULxMainMenuSubsystem> Menu;
};
