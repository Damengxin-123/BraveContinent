#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxTacticalSmoke.generated.h"

class ALxPlayerCharacter;
class UParticleSystemComponent;

/** 战术烟雾弹形成的短时遮挡区，位置及表现由服务端同步。 */
UCLASS(meta=(DisplayName="战术烟雾区"))
class LXARPG_API ALxTacticalSmoke : public AActor
{
    GENERATED_BODY()

public:
    /** 复用已有场景烟雾表现，区域本身不阻挡角色或投射物。 */
    ALxTacticalSmoke();

    /** 根据角色的服务端瞄准在近处投放烟雾，失败时保留背包物品。 */
    static bool Deploy(ALxPlayerCharacter& Player);

    /** 判断两名角色之间的视线是否穿过有效的烟雾。 */
    static bool Obscures(const AActor& Viewer, const AActor& Target);

protected:
    /** 烟雾由权威端定时消散，客户端随 Actor 一起释放表现。 */
    virtual void BeginPlay() override;

private:
    /** 复用的区域烟雾效果。 */
    UPROPERTY(VisibleAnywhere, Category="烟雾|表现", meta=(DisplayName="烟雾粒子"))
    TObjectPtr<UParticleSystemComponent> Visual;
};
