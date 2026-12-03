#include "BCStartupNavigationSubsystem.h"

#include "AI/NavigationSystemBase.h"
#include "EngineUtils.h"
#include "NavMesh/RecastNavMesh.h"

bool UBCStartupNavigationSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBCStartupNavigationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    UNavigationSystemBase::OnNavigationInitStartStaticDelegate().AddUObject(this, &ThisClass::PrepareInitialNavigation);
}

void UBCStartupNavigationSubsystem::Deinitialize()
{
    UNavigationSystemBase::OnNavigationInitStartStaticDelegate().RemoveAll(this);
    Super::Deinitialize();
}

void UBCStartupNavigationSubsystem::PrepareInitialNavigation(const UNavigationSystemBase& Navigation)
{
    UWorld* World = GetWorld();
    if (Navigation.GetWorld() != World) return;
    UNavigationSystemBase::OnNavigationInitStartStaticDelegate().RemoveAll(this);

    // 新生成的静态导航由 UE 自动标记。已保存的导航也要采集本次进入游戏时的碰撞。
    // Recast 在完成后会清除此标记，后续移动和生成物体沿用静态寻路数据。
    for (TActorIterator<ARecastNavMesh> It(World); It; ++It)
    {
        if (It->GetRuntimeGenerationMode() == ERuntimeGenerationType::Static)
        {
            It->MarkRequiresInitialRebuild();
        }
    }
}
