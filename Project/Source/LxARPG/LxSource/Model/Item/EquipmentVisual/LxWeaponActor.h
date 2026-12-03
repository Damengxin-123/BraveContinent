#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxWeaponActor.generated.h"

class ULxCharacterAnchorPointComponent;
class UStaticMeshComponent;

/** 装备在手部的武器实体；子类可直接在视口中把技能释放点移至杖尖。 */
UCLASS(Blueprintable, DisplayName="武器实体", HideCategories=(Input,Replication,Networking,Collision,Physics,LOD,Navigation,Actor,WorldPartition,DataLayers,HLOD))
class LXARPG_API ALxWeaponActor : public AActor
{
    GENERATED_BODY()
public:
    /** 建立武器网格和随网格移动的释放点。 */
    ALxWeaponActor();

    /** 持握模型，也是武器挂在手部的根组件。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="武器|外观", meta=(DisplayName="武器模型"))
    TObjectPtr<UStaticMeshComponent> WeaponMesh;

    /** 技能的局部发射位置和朝向，运行时随手部动画更新。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="武器|施法", meta=(DisplayName="技能释放点"))
    TObjectPtr<ULxCharacterAnchorPointComponent> ReleasePoint;
};
