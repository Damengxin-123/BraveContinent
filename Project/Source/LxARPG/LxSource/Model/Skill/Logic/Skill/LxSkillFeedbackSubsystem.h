#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "LxSource/Model/Skill/DataType/LxSkillFeedback.h"
#include "LxSkillFeedbackSubsystem.generated.h"

class ALxBaseCharacter;

/** 仅在当前游戏世界维护施法反馈窗口，由权威端向施法者的订阅者投递结果。 */
UCLASS(DisplayName="技能反馈子系统")
class LXARPG_API ULxSkillFeedbackSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 在技能实际释放时登记一次施法并返回独立标识。 */
	FGuid BeginCast(ALxBaseCharacter* Caster, FGameplayTag SkillId, bool bNotifyRelease = true, bool bTransaction = false);

	/** 接收一次目标命中或实际暴击，并同步广播给该角色的监听者。 */
	void SubmitTargetFeedback(FGuid CastId, ELxEquipmentTrigger Event, AActor* Target);

	/** 关闭窗口，仅在允许打空且没有命中过角色时广播未命中。 */
	void FinishCast(FGuid CastId, bool bAllowMiss);

	/** 世界卸载时清理尚未到期的反馈。 */
	virtual void Deinitialize() override;

private:
	/** 单次释放的接收窗口与目标去重记录。 */
	struct FCastRecord
	{
		/** 接收反馈的角色，弱引用允许角色随时离场。 */
		TWeakObjectPtr<ALxBaseCharacter> Caster;
		/** 按本次施法来源选择唯一的装备触发入口。 */
		bool bTransaction = false;
		/** 技能标签快照，与角色当前选用的技能无关。 */
		FGameplayTag SkillId;
		/** 按世界游戏时间计算的最后有效时刻，单位秒。 */
		double Deadline = 0.00;
		/** 回收无人继续投递的长效技能记录。 */
		FTimerHandle ExpiryTimer;
		/** 保留命中过的对象身份，销毁目标不会减少本次计数。 */
		TSet<TWeakObjectPtr<AActor>> HitCharacters;
	};

	/** 以施法标识直接定位记录，避免逐帧遍历。 */
	TMap<FGuid, FCastRecord> Casts;

	/** 定时清理单条记录，保留恰好在截止时刻到达的反馈。 */
	void ExpireCast(FGuid CastId);
};
