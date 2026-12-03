#pragma once

#include "CoreMinimal.h"
#include "LxEnergyBeamUnit.h"
#include "LxSource/Model/Skill/DataType/SkillUnit/LxSkillElementAbnormalSpec.h"
#include "LxDefenseTowerBeamSkill.generated.h"

class ALxBaseCharacter;
class ALxElementAbnormalAttachSkillUnitActor;

/** 防御塔的一条持续能量光束，命中后维持一个独立的燃烧来源。 */
UCLASS(Blueprintable, meta=(DisplayName="晶石光束"))
class LXARPG_API ALxDefenseTowerBeamSkill : public ALxEnergyBeamUnit
{
	GENERATED_BODY()

public:
	/** 配置蓝色束体和周期燃烧的默认数值。 */
	ALxDefenseTowerBeamSkill();

	/** 在权威端从释放者锚点向指定目标启动光束。 */
	bool StartTracking(ALxBaseCharacter& Target);

	/** 光束销毁时移除本实例的燃烧。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/** 首次确认命中后将燃烧依附到锁定目标。 */
	void ApplyBurn(ALxSkillUnitActor* Unit, const FLxSkillUnitResult& Hit);

	/** 光束停止时立即撤销对应的燃烧来源。 */
	void HandleBeamFinished(ALxSkillUnitActor* Unit, const FLxSkillUnitResult& Result);

	/** 幂等清理燃烧单元，保留目标身上其他来源的燃烧。 */
	void ClearBurn();

	/** 日光下可见的蓝色束体辉光。 */
	UPROPERTY(EditDefaultsOnly, Category="晶石光束|表现", meta=(DisplayName="光束颜色"))
	FLinearColor BeamColor = FLinearColor(0.10f, 0.75f, 4.00f);

	/** 外束半径，单位为米。 */
	UPROPERTY(EditDefaultsOnly, Category="晶石光束|表现", meta=(DisplayName="光束半径（米）", ClampMin="0.01", Units="m", Delta="0.01"))
	float BeamRadiusMeters = 0.08f;

	/** 命中后的每次基础火焰伤害。 */
	UPROPERTY(EditDefaultsOnly, Category="晶石光束|燃烧", meta=(DisplayName="每次基础火焰伤害", ClampMin="0.00"))
	float BurnDamage = 12.00f;

	/** 燃烧的火焰伤害结算间隔，单位为秒。 */
	UPROPERTY(EditDefaultsOnly, Category="晶石光束|燃烧", meta=(DisplayName="燃烧间隔（秒）", ClampMin="0.10", Units="s", Delta="0.01"))
	float BurnIntervalSeconds = 0.50f;

	/** 现有的燃烧异常粒子效果。 */
	UPROPERTY(EditDefaultsOnly, Category="晶石光束|燃烧", meta=(DisplayName="燃烧粒子"))
	TSoftObjectPtr<UNiagaraSystem> BurnVisual;

	/** 由这一条光束持有的元素异常单元。 */
	TWeakObjectPtr<ALxElementAbnormalAttachSkillUnitActor> Burn;
};
