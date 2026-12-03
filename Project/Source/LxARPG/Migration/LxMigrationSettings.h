#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LxMigrationSettings.generated.h"

/** 代码迁移阶段的运行接入设置，避免缺少旧数据时自动建立第二套游戏流程。 */
UCLASS(config=Game, defaultconfig, meta=(DisplayName="LxARPG 代码迁移"))
class LXARPG_API ULxMigrationSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    /** 配好 LxARPG 数据表、界面和游戏入口后启用；修改后重新启动游戏会话。 */
    UPROPERTY(EditAnywhere, config, Category="运行接入", meta=(DisplayName="启用 LxARPG 运行子系统", ConfigRestartRequired=true))
    bool bEnableRuntimeSystems = false;

    /** 将迁移选项归入项目游戏设置。 */
    virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
