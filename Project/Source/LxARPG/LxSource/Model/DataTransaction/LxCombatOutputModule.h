#pragma once
#include "CoreMinimal.h"
#include "LxManagedDamageCalculationFlow.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillEntryPackage.h"
#include "LxCombatOutputModule.generated.h"

class ULxSkill;
class ALxSkillUnitActor;
class ULxCharacterDataTransactionComponent;

/** 攻击方专用输出模块，生成最终输出包，目标端的减伤与资源扣除由数据管理组件执行。 */
UCLASS(meta=(DisplayName="角色伤害输出模块"))
class LXARPG_API ULxCombatOutputModule final : public UObject
{
	GENERATED_BODY()
	friend class ULxCharacterCombatManagementComponent;
	friend class ULxCharacterDataTransactionComponent;

	/** 读取所属攻击者。 */
	AActor* GetOwner() const;
	/** 内部查询本角色的事务入口。 */
	ULxCharacterDataTransactionComponent* GetTransaction() const;

	/** 处理技能命中效果。 */
	void ProcessSkillHitEffects(ULxSkill* SourceSkill, const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, const TArray<AActor*>& HitTargets, bool bPersistentEffect = false, ALxSkillUnitActor* PersistentSourceSkillUnit = nullptr);

	/** 解除持续技能效果。 */
	void RemovePersistentSkillEffects(ALxSkillUnitActor* SourceSkillUnit, const TArray<AActor*>& EffectTargets);

	/** 构建输出效果包。 */
	bool BuildOutgoingEffectPackage(const FLxEffectPackage& InSourceEffectPackage, AActor* TargetActor, FLxEffectPackage& OutEffectPackage);
	/** 转换技能词条，持续技能的多组效果共用一个来源。 */
	void BuildEffectPackagesFromSkillEntries(ULxSkill* SourceSkill, const TArray<FLxSkillEntryPackage>& InSkillEntryPackages,
		TArray<FLxEffectPackage>& OutEffectPackages, bool bPersistentEffect, ALxSkillUnitActor* PersistentSourceSkillUnit) const;
};
