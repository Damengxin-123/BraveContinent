#include "Migration/LxMigrationSettings.h"
#include "LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxSource/Systems/SaveSystem/LxPlayerSettingsSubsystem.h"
#include "LxSource/UI/Minimap/LxMinimapSubsystem.h"

// 未启用时只装载反射类型，不初始化旧数据表、菜单、存档和界面实例。
bool ULxGameInstanceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    return Super::ShouldCreateSubsystem(Outer) && GetDefault<ULxMigrationSettings>()->bEnableRuntimeSystems;
}

bool ULxLocalPlayerSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    return Super::ShouldCreateSubsystem(Outer) && GetDefault<ULxMigrationSettings>()->bEnableRuntimeSystems;
}

bool ULxMainMenuSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    return Super::ShouldCreateSubsystem(Outer) && GetDefault<ULxMigrationSettings>()->bEnableRuntimeSystems;
}

bool ULxLANSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    return Super::ShouldCreateSubsystem(Outer) && GetDefault<ULxMigrationSettings>()->bEnableRuntimeSystems;
}

bool ULxPlayerSettingsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    return Super::ShouldCreateSubsystem(Outer) && GetDefault<ULxMigrationSettings>()->bEnableRuntimeSystems;
}

bool ULxMinimapSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    return Super::ShouldCreateSubsystem(Outer) && GetDefault<ULxMigrationSettings>()->bEnableRuntimeSystems;
}
