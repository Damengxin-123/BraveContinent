#pragma once

#include "CoreMinimal.h"
#include "LxCharacterDataModules.h"
#include "LxManagedDamageCalculationFlow.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillEntryPackage.h"
#include "LxManagedEffectModules.generated.h"

class ALxAICharacter;
class ULxCharacterDataTransactionComponent;

/** 由角色数据管理组件持有，负责目标承伤、战斗记忆和受击联动。 */
UCLASS(meta=(DisplayName="角色效果处理模块"))
class LXARPG_API ULxManagedEffectProcessModule final : public ULxCharacterDataModule
{
	GENERATED_BODY()
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxCharacterDataManagementComponent;

	/** 接收输入效果包。 */
	bool ReceiveIncomingEffectPackage(const FLxEffectPackage& InEffectPackage, FLxDamageReceiveResult& OutDamageReceiveResult, bool bApplyResult = true);

	/** 按本角色配置创建独立的计算流程。 */
	void EnsureDamageCalculationFlow();

	/** 一次提交护盾和生命损耗。 */
	void ApplyDamageReceiveResultToTarget(const FLxDamageReceiveResult& Result);

	/** 命中时按概率向统一词条时钟提交中毒。 */
	void TryApplyMonsterPoison(ALxAICharacter& Attacker);

	/** 记录队伍成员的实际攻击与受击目标。 */
	void RecordPartyHit(AActor* Source);

	/** 实际命中后更新兽裔充能。 */
	void RecordAncestryHit(FGameplayTag SkillID);

	/** 当前角色计算流程。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxManagedDamageCalculationFlow> DamageCalculationFlow;

	/** 队长最近实际命中的敌人。 */
	TWeakObjectPtr<ALxBaseCharacter> LastPartyTarget;
	/** 队长命中时刻，单位为秒。 */
	double LastPartyHitSeconds = 0.00;
	/** 最近威胁队伍的敌人。 */
	TWeakObjectPtr<ALxBaseCharacter> LastPartyThreat;
	/** 最近受威胁时刻，单位为秒。 */
	double LastPartyThreatSeconds = 0.00;
	/** 连续命中次数。 */
	int32 ConsecutiveHits = 0;
	/** 上一次兽裔命中时刻，单位为秒。 */
	double LastHitTime = -1.00;
};

/** 角色独立的持久来源表，刷新时只更改指定来源，不重放即时伤害和恢复。 */
UCLASS(meta=(DisplayName="角色效果缓存模块"))
class LXARPG_API ULxManagedEffectCacheModule final : public ULxCharacterDataModule
{
	GENERATED_BODY()
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxCharacterDataManagementComponent;

	/** 应用或更新缓存效果包。 */
	bool ApplyOrUpdateCachedEffectPackage(FName EffectCacheHandle, const FLxEffectPackage& InEffectPackage);

	/** 移除缓存效果包。 */
	bool RemoveCachedEffectPackage(FName EffectCacheHandle);

	/** 清空缓存效果包。 */
	void ClearCachedEffectPackages();

	/** 获取缓存效果包数量。 */
	int32 GetCachedEffectPackageCount() const;

	/** 以指定句柄替换常驻数值和状态。 */
	bool ReplaceSource(FName Handle, const FLxEffectPackage& Package);

	/** 只保存可撤回的常驻数据。 */
	UPROPERTY(Transient)
	TMap<FName, FLxEffectPackage> CachedEffectPackages;
};

/** 负责校验效果目标、补齐来源、跨角色投递与接收分流。 */
UCLASS(meta=(DisplayName="角色效果传递模块"))
class LXARPG_API ULxManagedEffectTransferModule final : public ULxCharacterDataModule
{
	GENERATED_BODY()
	friend class ULxCharacterDataTransactionComponent;

	/** 向目标发送效果包。 */
	bool SendEffectPackageToTarget(const FLxEffectPackage& InEffectPackage, AActor* TargetActor);

	/** 向多个目标发送效果包。 */
	void SendEffectPackageToTargets(const FLxEffectPackage& InEffectPackage, const TArray<AActor*>& TargetActors);

	/** 接收效果包。 */
	bool ReceiveEffectPackage(const FLxEffectPackage& InEffectPackage);

	/** 保护反伤和回调引发的嵌套投递。 */
	int32 DispatchDepth = 0;
};
