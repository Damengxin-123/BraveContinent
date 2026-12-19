#pragma once

#include "CoreMinimal.h"
#include "LxCharacterDataModules.h"
#include "LxEntryEffectDataModule.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxBuff;
class ULxItemBase;
class ULxEntryObjectBase;
class ULxEntryObjectCreateBuff;
struct FLxSkillFeedback;

/** 角色词条生效模块，统一处理常驻来源、即时使用、战斗触发、周期与到期撤回。 */
UCLASS(meta=(DisplayName="角色词条生效模块"))
class LXARPG_API ULxEntryEffectDataModule final : public ULxCharacterDataModule
{
	GENERATED_BODY()

	friend class ULxCharacterDataManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxBaseAttributeDataModule;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FLxIndependentItemManagementTest;
	friend class FLxIndependentEffectsTest;
#endif
	friend class ULxManagedEffectProcessModule;

	/** 分发已经完成承伤结算的条目。 */
	void ApplyResolvedEffects(const FLxEffectPackage& Package);

	/** 判定最近五秒的战斗活动。 */
	bool RecentlyInCombat() const;

	/** 怪物中毒刷新同一来源，每秒生效一次。 */
	void StartPoison(AActor* Source);

	/** 撤回中毒状态和待处理的伤害。 */
	void ClearPoison();

	/** 激活统一的效果时钟。 */
	void EnsureClock();

	/** 按世界时间推进怪物中毒与兽裔充能。 */
	void AdvanceCombatEffects(double Now);

	/** 刷新兽裔魔力输出加成。 */
	void StartCharge(float Percent);

	/** 当前中毒的攻击来源。 */
	TWeakObjectPtr<AActor> PoisonSource;
	/** 下一次中毒伤害时刻，单位为秒。 */
	double NextPoison = -1.00;
	/** 中毒结束时刻，单位为秒。 */
	double PoisonEnd = -1.00;
	/** 充能结束时刻，单位为秒。 */
	double ChargeEnd = -1.00;

	/** 把角色和种族的常驻词条编译为基础属性末层。 */
	void BuildBaseEntries(const TArray<FLxEntryQuote>& Quotes, FGameplayTag CharacterTag, FLxEffectPackage& Result);

	/** 在服务端分发效果并限定递归深度。 */
	void ApplyItemEffects(const FLxEffectPackage& InEffectPackage);

	/** 按装备来源增减增益引用。 */
	void SyncEquipmentBuffGrantEffects(const TArray<FLxBuffGrantEffect>& InBuffGrantEffects);

	/** 同步职业增益引用。 */
	void SyncProfessionBuffGrantEffects(const TArray<FLxBuffGrantEffect>& InBuffGrantEffects);

	/** 重建装备词条和条件触发。 */
	void RefreshEquipmentEntryPackage();

	/** 结算装备命中和施法触发。 */
	void HandleEquipmentSkillFeedback(const FLxSkillFeedback& Feedback);

	/** 重建持续增益。 */
	void RefreshBuffEntryPackage();

	/** 重算职业效果并移除失效来源。 */
	void RefreshProfessionEffectPackages();

	/** 在消耗品使用成功后结算一次词条。 */
	void HandleBackpackItemUsed(ULxItemBase* UsedItem);

	/** 重建增益周期表，保留未变更的实例已经等待的时间。 */
	void RefreshSchedule(const TArray<ULxBuff*>& Buffs);

	/** 按世界时间结算已到期的周期和剩余时长。 */
	void ProcessDueEntries();

	/** 注销词条批次并清理绑定在物品实例上的记录。 */
	void Shutdown();

	/** 退出全局词条批次，不影响其他角色。 */
	void StopClock();

	/** 每个词条实例的下次生效时刻，单位为秒。 */
	TMap<TWeakObjectPtr<ULxEntryObjectBase>, double> NextActivation;

	/** 最近一次战斗的世界时间，脱战词条使用。 */
	double LastCombatTime = -1.00;

	/** 需要在技能反馈时结算的词条。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULxEntryObjectCreateBuff>> EquippedTriggerEntries;

	/** 以装备为来源的增益引用次数。 */
	TMap<FGameplayTag, int32> EquipmentBuffSourceCounts;

	/** 以职业为来源的增益引用次数。 */
	TMap<FGameplayTag, int32> ProfessionBuffSourceCounts;

	/** 撤回失效职业时使用原有来源上下文。 */
	TMap<FName, FLxEffectSourceContext> ProfessionSources;

	/** 限制循环词条造成的递归。 */
	int32 EffectDepth = 0;
};
