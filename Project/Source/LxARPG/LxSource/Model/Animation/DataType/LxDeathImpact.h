#pragma once

#include "CoreMinimal.h"
#include "LxDeathImpact.generated.h"

/** 同一次致命命中的物理信息，随死亡状态送达观察者。 */
USTRUCT()
struct FLxDeathImpact
{
	GENERATED_BODY()
	/** 指向受击者的力方向，未知时为零。 */
	UPROPERTY() FVector Direction = FVector::ZeroVector;
	/** 命中世界坐标，单位为引擎厘米。 */
	UPROPERTY() FVector Point = FVector::ZeroVector;
	/** 是否记录了真实接触位置。 */
	UPROPERTY() bool bHasPoint = false;
	/** 命中的刚体骨骼，可为空。 */
	UPROPERTY() FName Bone;
	/** 禁用移动前的世界速度，单位为引擎厘米每秒。 */
	UPROPERTY() FVector TravelVelocity = FVector::ZeroVector;
};
