#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionProfile.h"
#include "LxMotionCalculationModule.generated.h"

/** 在游戏线程把采样值、动作配置和可用属性计算为只读播放指令。 */
UCLASS(DefaultToInstanced, EditInlineNew, DisplayName="运动动画计算模块")
class LXARPG_API ULxMotionCalculationModule final : public UObject
{
	GENERATED_BODY()
public:
	/** 计算步态、资源、动画层、速率、时长及进度。 */
	FLxMotionPlayback Build(const FLxCharacterMotionSignal& Signal, bool bAction, const struct FLxMotionState* ExplicitState = nullptr) const;
	/** 为共用骨架的无动画图角色计算步频。 */
	static float StrideRate(float MetersPerSecond, float Reference, float Min, float Max);
private:
	/** 只有角色提供属性功能且属性有效时才返回该倍率，否则为一。 */
	float ReadRate(const class ULxCharacterDataTransactionComponent* Data, FGameplayTag Attribute) const;
};
