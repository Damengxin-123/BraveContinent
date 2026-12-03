#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "BCStartupNavigationSubsystem.generated.h"

class UNavigationSystemBase;

/** 游戏世界启动时合并编辑期间的场景改动，交给引擎一次性生成静态导航。 */
UCLASS(meta=(DisplayName="开场导航更新"))
class UBCStartupNavigationSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

protected:
    /** 仅在独立游戏和编辑器试玩的世界中启用。 */
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    /** 在导航系统收集几何前监听本世界的首次初始化。 */
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    /** 世界提前退出或未创建导航系统时清理监听。 */
    virtual void Deinitialize() override;

private:
    /** 让已随关卡载入的静态网格也走引擎的首次生成流程。 */
    void PrepareInitialNavigation(const UNavigationSystemBase& Navigation);
};
