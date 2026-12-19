#pragma once

#include "CoreMinimal.h"
#include "LxManagedItemModuleBase.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestRuntimeData.h"
#include "LxManagedQuestModule.generated.h"

/** 玩家任务进度发生变化时触发，供事务接口、交互和任务界面刷新。 */
DECLARE_MULTICAST_DELEGATE(FManagedOnLxQuestProgressChanged);

/** 角色物品管理组件持有的任务模块，负责保存任务运行状态和执行基础状态迁移。 */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced, DisplayName="物品管理·角色任务模块")
class LXARPG_API ULxManagedQuestModule : public ULxManagedItemModuleBase
{
	GENERATED_BODY()

public:
	/** 获取指定任务当前状态；没有记录时返回未接取。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="获取任务状态")
	ELxQuestRuntimeState GetQuestState(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 判断任务是否未接取且实际任务配置中的全部直接前置任务均已完成。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="能否接取任务")
	bool CanAcceptQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 通过对话接取任务，仅无目标任务立即设为可提交。 */
	UFUNCTION(BlueprintCallable, Category="角色|任务", DisplayName="接取对话型任务")
	bool AcceptDialogueQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId);

	/** 由野外死亡结算记录击杀，头目也算对应档位的普通目标。 */
	void RecordFieldKill(int32 Tier, bool bElite, FGameplayTag MonsterKind = {});

	/** 在接取、穿戴和背包变动时检查持有目标，达标后不会因制作消耗而回退。 */
	void RefreshItemGoals();

	/** 记录已成功的使用行为，特殊目标可带上当次技能实例。 */
	void RecordItemUse(FGameplayTag Item, FGuid ActionInstanceId = {});

	/** 配方整批结算成功后，登记实际制作数量。 */
	void RecordCraftedItem(FGameplayTag Item, int32 Quantity);

	/** 判断指定任务当前是否允许提交。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="能否提交任务")
	bool CanSubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 提交可提交状态的任务，并把任务设为已完成。 */
	UFUNCTION(BlueprintCallable, Category="角色|任务", DisplayName="提交任务")
	bool SubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId);

	/** 判断指定任务是否已经完成。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="任务是否已完成")
	bool IsQuestCompleted(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 向玩法和界面提供仍在当前任务索引中的进度。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="获取全部任务记录")
	TArray<FLxQuestRuntimeRecord> GetAllQuestRecords() const;

	/** 保存时保留完整原始记录，重新挂接系列后仍能恢复旧进度。 */
	const TArray<FLxQuestRuntimeRecord>& GetQuestRecordsForSave() const { return QuestRecords; }

	/** 直接恢复任务状态，不重新接取、提交或发奖；关闭应用时只验证。 */
	bool RestoreQuestSaveData(const TArray<FLxQuestRuntimeRecord>& InRecords, bool bApply = true);

	/** 按已完成任务计算声望，扣除该阵营已结算的兑换开支。 */
	UFUNCTION(BlueprintPure, Category="角色|声望", DisplayName="获取阵营声望")
	int32 GetReputation(ELxReputationFaction Faction) const;
	/** 已获得的市政荣誉称号，无相关贡献时返回空文本。 */
	UFUNCTION(BlueprintPure, Category="角色|称号", DisplayName="获取荣誉称号")
	FText GetHonorTitle() const;
	/** 格式化NPC所展示的个人声望和称号记录。 */
	FText GetCivicRecordText() const;
	/** 在兑换开始前预扣声望，无权威或余额不足时拒绝。 */
	bool SpendReputation(ELxReputationFaction Faction, int32 Amount);
	/** 背包结算失败时还原本次预扣。 */
	void RefundReputation(ELxReputationFaction Faction, int32 Amount);
	/** 返回需要写入个人档的声望开支。 */
	const TArray<int32>& GetReputationSpent() const { return ReputationSpent; }
	/** 验证旧档或恢复各阵营声望开支。 */
	bool RestoreReputationSpent(const TArray<int32>& Values, bool bApply);

	/** 任务进度在本地或网络同步后发生变化时触发。 */
	FManagedOnLxQuestProgressChanged OnQuestProgressChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** 仅在目标变化时提交进度并通知界面。 */
	void UpdateGoals(int32 KillTier, bool bElite, FGameplayTag UsedItem, FGameplayTag MonsterKind = {}, bool bDeliveryOnly = false,
		FGuid ActionInstanceId = {});

	/** 防止背包奖励回调同步重入提交逻辑。 */
	bool bSubmittingQuest = false;
	/** 判断系列ID和任务ID是否组成有效的父子标签关系。 */
	static bool IsQuestIdentityValid(const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId);

	/** 查找指定任务的可修改运行时记录。 */
	FLxQuestRuntimeRecord* FindQuestRecord(const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId);

	/** 查找指定任务的只读运行时记录。 */
	const FLxQuestRuntimeRecord* FindQuestRecord(const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId) const;

	/** 判断当前实例是否允许修改服务器权威任务状态。 */
	bool CanModifyQuestState() const;

	/** 广播任务状态变化，并同步通知独立物品模块监听者。 */
	void BroadcastQuestProgressChanged();

	/** 客户端收到任务记录复制结果后广播刷新事件。 */
	UFUNCTION(Category="角色|任务", DisplayName="同步任务记录")
	void OnRep_QuestRecords();

	/** 玩家持有的任务状态记录；只向所属客户端同步。 */
	UPROPERTY(SaveGame, ReplicatedUsing=OnRep_QuestRecords, VisibleAnywhere, BlueprintReadOnly, Category="角色|任务",
		DisplayName="任务记录", meta=(AllowPrivateAccess="true"))
	TArray<FLxQuestRuntimeRecord> QuestRecords;
	/** 声望开支按阵营枚举存档并同步给角色本人。 */
	UPROPERTY(Replicated)
	TArray<int32> ReputationSpent;
};
