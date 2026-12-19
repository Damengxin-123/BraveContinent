#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxRuneSkillTypes.h"
#include "LxManagedItemModuleBase.h"
#include "LxManagedSkillBackpackModule.generated.h"

class ULxItemSlotData;
class ULxItemBase;
class ULxSkillItem;

/** 技能封装返回后通知发起草稿的组装界面。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FManagedOnLxRuneSkillSubmitted, FGuid, const FText&);

/** 技能背包组件，用于保存角色已经拥有的技能物品，并为技能背包 UI 提供槽位数据。 */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced, DisplayName="物品管理·技能背包模块")
class LXARPG_API ULxManagedSkillBackpackModule : public ULxManagedItemModuleBase
{
	GENERATED_BODY()

	friend class ULxCharacterItemManagementComponent;

public:
	ULxManagedSkillBackpackModule();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 按标签 ID 批量永久添加技能物品；技能背包中同一种技能只保留一份。 */
	UFUNCTION(BlueprintCallable, Category="技能|技能背包", DisplayName="批量添加技能物品", meta=(Categories="物品.技能"))
	bool AddSkillItemsByTagID(const TArray<FGameplayTag>& InSkillItemIDTags);

	/** 同步全部已穿戴装备授予的技能；空列表回收装备独占技能，永久技能不受影响。 */
	void SyncEquipmentGrantedSkillItems(const TArray<FGameplayTag>& InSkillItemIDTags);

	/** 获取所有技能背包槽位。 */
	UFUNCTION(BlueprintCallable, Category="技能|技能背包", DisplayName="获取所有技能槽位")
	void GetAllSkillItemSlots(TArray<ULxItemSlotData*>& OutSkillItemSlots) const;

	/** 按技能物品标签筛选技能槽位。传入空标签时返回全部技能槽位。 */
	UFUNCTION(BlueprintCallable, Category="技能|技能背包", DisplayName="按标签筛选技能槽位", meta=(Categories="物品.技能"))
	void QuerySkillItemSlotsByTag(FGameplayTag InSkillTag, TArray<ULxItemSlotData*>& OutSkillItemSlots) const;

	/** 按技能物品标签 ID 查找角色已拥有的技能物品，供服务端校验施法请求。 */
	UFUNCTION(BlueprintPure, Category="技能|技能背包|网络", DisplayName="按标签ID获取技能物品", meta=(Categories="物品.技能"))
	ULxSkillItem* FindSkillItemByTagID(FGameplayTag InSkillItemIDTag) const;

	/** 按稳定实例标识获取已封装的自制技能。 */
	UFUNCTION(BlueprintPure, Category="技能|符文", DisplayName="查找自制技能")
	ULxSkillItem* FindRuneSkill(FGuid Id) const;

	/** 查询本角色已经习得的魔法技术。 */
	UFUNCTION(BlueprintPure, Category="技能|符文", DisplayName="获取已学符文")
	TArray<FLxRuneDisplayData> GetLearnedRunes() const;

	/** 由任务、掉落或其他权威奖励永久授予符文。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="技能|符文", DisplayName="永久学习符文")
	bool LearnRune(FName RuneId);

	/** 商店实扣金币后标记待习得的符文，只在卷轴实际被学习时计入教学任务。 */
	void RecordPaidRunePurchase(FName RuneId);

	/** 从技能背包读取自制技能配方，供组装界面打开独立草稿。 */
	const FLxRuneSkillRecipe* FindRuneRecipe(FGuid Id) const;
	/** 角色当前能为每个阶段使用的修饰数量。 */
	UFUNCTION(BlueprintPure, Category="技能|符文", DisplayName="获取修饰符文槽上限")
	int32 GetRuneModifierLimit() const;
	/** 角色职业提供的常驻修饰槽数量。 */
	int32 GetBaseRuneModifierLimit() const;
	/** 卸下法典后保留自制技能，重新满足槽位条件即可施放。 */
	bool CanCastRuneRecipe(FGuid Id) const;

	/** 获取当前角色符文与自制技能记录，供角色存档使用。 */
	const FLxRuneSkillBook& GetRuneBook() const { return RuneBook; }

	/** 校验或恢复角色符文记录，保留同一实例的物品对象。 */
	bool RestoreRuneBook(const FLxRuneSkillBook& Book, bool bApply);

	/** 比较新旧孔位并计算实际封装费用。 */
	int32 CrystalCost(const FLxRuneSkillRecipe& Draft) const;
	/** 统计背包中可消费的符文水晶。 */
	int64 CrystalBalance() const;
	/** 根据职业身份永久授予符文。 */
	void GrantProfessionRunes(FGameplayTag Profession);
	/** 提交权威封装，成功后新建或更新技能物品。 */
	FText CommitRuneSkill(FLxRuneSkillRecipe Recipe);

	/** 请求封装当前草稿，结果由封装回调返回。 */
	bool RequestRuneSkill(const FLxRuneSkillRecipe& Recipe, FGuid RequestId);

	/** 客户端和本地主机共用的封装结果事件。 */
	FManagedOnLxRuneSkillSubmitted OnRuneSkillSubmitted;

private:
	/** 符文和配方经复制后，在本地构建只读技能物品用于界面。 */
	UFUNCTION()
	void OnRep_RuneBook();

	/** 批量构建变化的技能并更新列表，失败时保留现有技能。 */
	bool ApplyRuneBook(const FLxRuneSkillBook& Book, bool bApply, FText& Error, int32 Cost = 0);

	/** 等待背包事务结束后处理新卷轴。 */
	void ScheduleRuneIntake();
	/** 批量学习入包卷轴并兑换多余数量。 */
	void ProcessRuneIntake();
	/** 当前已安排的背包变化处理。 */
	FTimerHandle IntakeTimer;
	/** 仅用于本次背包入包处理，不作为额外的持久化符文状态。 */
	TSet<FName> PendingPaidRuneLessons;
	/** 保护封装扣费和技能提交期间的同步回调。 */
	bool bCommittingRune = false;
	/** 解绑背包通知并取消待处理计时器。 */
	virtual void OnModuleShutdown() override;

	/** 已额外习得的技术与封装记录，由权威端同步给拥有者。 */
	UPROPERTY(ReplicatedUsing=OnRep_RuneBook)
	FLxRuneSkillBook RuneBook;

	/** 客户端及服务端已经构建成物品的配方，用于增量更新。 */
	TMap<FGuid, FLxRuneSkillRecipe> AppliedRuneRecipes;

	/** 初始化技能物品槽位并同步网络快照。 */
	virtual void OnModuleInitialize() override;

	/** 添加一项技能标签，仅作为批量添加接口的内部步骤。 */
	bool AddSkillItemByTagID(FGameplayTag InSkillItemIDTag);

	/** 接管一个已创建技能物品，仅作为模块内部创建流程。 */
	bool AddSkillItemObject(ULxSkillItem* InSkillItem);

	/** 服务端技能列表同步到客户端后重建技能物品和显示槽位。 */
	UFUNCTION(Category="技能|技能背包|网络", DisplayName="技能背包同步")
	void OnRep_ReplicatedSkillItemIDTags();

	/** 将服务端当前技能物品列表写入网络复制快照。 */
	void SyncReplicatedSkillItemIDTags();

	/** 根据技能物品列表重建技能槽位，保持槽位数量与技能数量一致。 */
	void RebuildSkillItemSlots();

	/** 查找是否已经拥有指定技能物品。 */
	bool ContainsSkillItem(FGameplayTag InSkillItemIDTag) const;

	/** 槽位内容变化时刷新技能背包数据。 */
	UFUNCTION()
	void HandleSkillSlotChanged(ULxItemBase* InItemData);

	/** 技能物品列表。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="技能|技能背包", DisplayName="技能物品列表", meta=(AllowPrivateAccess="true"))
	TArray<TObjectPtr<ULxSkillItem>> SkillItemList;

	/** 技能物品槽位列表。槽位数量始终等于当前技能物品数量。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="技能|技能背包", DisplayName="技能物品槽位列表", meta=(AllowPrivateAccess="true"))
	TArray<TObjectPtr<ULxItemSlotData>> SkillItemSlotList;

	/** 用于网络复制的技能物品标签 ID 列表。 */
	UPROPERTY(ReplicatedUsing=OnRep_ReplicatedSkillItemIDTags, VisibleAnywhere, Category="技能|技能背包|网络", DisplayName="网络同步技能列表")
	TArray<FGameplayTag> ReplicatedSkillItemIDTags;

	/** 仅由装备临时提供的技能；永久习得后移出此集合，避免卸装误删。 */
	UPROPERTY(Transient, VisibleAnywhere, Category="技能|技能背包", DisplayName="装备独占技能")
	TSet<FGameplayTag> EquipmentOnlySkillItemIDTags;
};
