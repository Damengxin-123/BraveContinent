#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LxCharacterFlightTypes.generated.h"


/** 飞行运动配置；对外采用米和秒，运行时量化为两位小数。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色飞行配置"))
struct LXARPG_API FLxCharacterFlightConfig
{
	GENERATED_BODY()
	/** 最大飞行速度，单位米每秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色|飞行", meta=(DisplayName="飞行速度", Units="m/s", ClampMin="0.01", Delta="0.01"))
	float Speed = 6.00f;
	/** 飞行加速度，单位米每平方秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色|飞行", meta=(DisplayName="飞行加速度（米/秒²）", ClampMin="0.01", Delta="0.01"))
	float Acceleration = 20.00f;
	/** 松开移动输入后的制动减速度，单位米每平方秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色|飞行", meta=(DisplayName="飞行制动减速度（米/秒²）", ClampMin="0.01", Delta="0.01"))
	float Braking = 12.00f;
	/** 检查参数是否有限且有效。 */
	bool IsValid() const;
	/** 返回已限制两位小数的配置。 */
	FLxCharacterFlightConfig Normalized() const;
};

/** 一次复制完整的飞行状态，避免开关和配置以不同次序到达。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色飞行同步状态"))
struct FLxCharacterFlightState
{
	GENERATED_BODY()
	/** 是否正在飞行。 */
	UPROPERTY(BlueprintReadOnly, meta=(DisplayName="正在飞行", Category="角色|飞行"))
	bool bActive = false;
	/** 本次飞行采用的运动配置。 */
	UPROPERTY(BlueprintReadOnly, meta=(DisplayName="飞行配置", Category="角色|飞行"))
	FLxCharacterFlightConfig Config;
};
