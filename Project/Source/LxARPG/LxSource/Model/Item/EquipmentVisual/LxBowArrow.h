#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxBowArrow.generated.h"

/** 由服务器推进和结算命中的猎弓箭矢。 */
UCLASS(DisplayName="猎弓箭矢")
class LXARPG_API ALxBowArrow : public AActor
{
    GENERATED_BODY()
public:
    /** 建立可复制的箭体。 */
    ALxBowArrow();
    /** 按拉弦比例设置本次飞行参数。 */
    void Configure(float Draw, bool bMagic);
    /** 扫掠本帧航段并结算首次碰撞。 */
    virtual void Tick(float DeltaSeconds) override;
private:
    /** 剩余射程，单位为米。 */
    float RemainingMeters = 0.00f;
    /** 当前箭速，单位为米每秒。 */
    float Speed = 0.00f;
    /** 本次命中基础伤害。 */
    float Damage = 0.00f;
};
