#pragma once

#include "CoreMinimal.h"
#include "LxRaySkillUnitActor.h"
#include "LxSingleRaySkillUnitActor.generated.h"

/** 单次射线效果单元，激活后只检测一次，并在保留短暂表现后销毁。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="单次射线效果单元")
class LXARPG_API ALxSingleRaySkillUnitActor : public ALxRaySkillUnitActor
{
	GENERATED_BODY()

public:
	virtual void ActivateSkillUnit_Implementation() override;
	/** 中止单次射线的提示期及后续判定。 */
	virtual void StopSkillUnit_Implementation() override;
	/** 取消单次射线的提示期及后续判定。 */
	virtual void CancelSkillUnit_Implementation() override;
	/** 离场时释放尚未执行的命中定时器。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 初始化单次射线的表现保留时间。 */
	UFUNCTION(BlueprintCallable, Category="技能单元|射线|单次", DisplayName="初始化单次射线参数")
	void InitializeSingleRayParameters(const FLxSingleRayEffectSpec& InSingleRaySpec);

protected:
	/** 当前单次射线的批量创建和表现参数。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="技能单元|射线|单次", DisplayName="单次射线参数")
	FLxSingleRayEffectSpec SingleRaySpec;

	/** 射线显示到执行单次命中之间的提示时间，零表示立即判定。 */
	UPROPERTY(EditDefaultsOnly, Category="技能单元|射线|单次", meta=(DisplayName="命中前提示时间", Units="s", ClampMin="0.00"))
	float VisualWarningSeconds = 0.00f;

private:
	/** 执行原有的单次射线检测和结果发布。 */
	void ResolveSingleRay();
	/** 提示期内等待执行判定的定时器。 */
	FTimerHandle ResolveSingleRayTimer;
};
