#pragma once

#include "LxARPG/LxSource/Model/Item/Crafting/LxItemManufacturingComponent.h"
#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxRuneSkillTypes.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFeedback.h"
#include "LxARPG/LxSource/Model/Effect/DataType/LxEffectTypes.h"
#include "LxCharacterItemManagementComponent.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxItemBase;
class ULxItemSlotData;
class ULxManagedBackpackModule;
class ULxManagedBuffModule;
class ULxManagedEquipmentModule;
class ULxManagedProfessionModule;
class ULxManagedQuestModule;
class ULxManagedSkillBackpackModule;

/** 角色物品管理组件，随角色创建并自动登记自身功能。 */
UCLASS(ClassGroup=(Custom), HideCategories=(Activation, Collision, Cooking, Tags, ComponentTick, ComponentReplication, AssetUserData), meta=(DisplayName="角色物品管理组件"))
class LXARPG_API ULxCharacterItemManagementComponent : public ULxCharacterComponentBase
{
	GENERATED_BODY()

public:
	/** 返回本组件固定提供的角色功能。 */
	virtual ELxCharacterFeature GetCharacterFeature() const override final { return ELxCharacterFeature::ItemManagement; }

	/** 创建六个独立的物品业务子对象。 */
	ULxCharacterItemManagementComponent();

	/** 初始化角色物品功能，重复调用不会重置。 */
	virtual void BaseComponentInitialize() override;

	/** 注册物品子对象并限定个人数据复制范围。 */
	virtual void ReadyForReplication() override;

protected:
	/** 在进入游戏时自动建立模块联系。 */
	virtual void BeginPlay() override;

	/** 退出时关闭计时器和内部监听。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class ALxPlayerCharacter;
	friend class ULxManagedManufacturingModule;
	friend class ULxManagedItemSaveModule;
	/** 制造业务和玩家加工会话。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedManufacturingModule> Manufacturing;
	/** 物品和快捷栏持久化。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxManagedItemSaveModule> ItemSave;
    /** 接收客户端标识，重新查询NPC节点和装备，拒绝客户端提交概率或费用。 */
    UFUNCTION(Server, Reliable, Category="物品制造|装备", DisplayName="服务端装备打造")
    void ServerCraft(ELxEquipmentCraftOperation Operation, FGuid ID, ULxInteractableComponent* NPC, int32 NodeIndex, int32 Revision,
        int32 EntryIndex, const FLxEquipmentSaveRecord& ExpectedState);
    /** 向拥有者发送结果，装备状态由容器复制同步。 */
    UFUNCTION(Client, Reliable, Category="物品制造|装备", DisplayName="接收装备打造结果")
    void ClientCraftResult(const FLxEquipmentCraftResult& Result);

	friend class ULxCharacterDataTransactionComponent;
	friend class ULxManagedBackpackModule;
	friend class ULxManagedEquipmentModule;
	friend class ULxManagedSkillBackpackModule;
	friend class ULxManagedBuffModule;
	friend class ULxManagedProfessionModule;
	friend class ULxManagedQuestModule;

	/** 仅供内部模块通过事务接口收发跨系统数据。 */
	ULxCharacterDataTransactionComponent* GetTransaction() const;

	/** 转发物品产生的效果包。 */
	void ApplyItemEffects(const FLxEffectPackage& InEffectPackage);

	/** 背包变化后更新任务与概况。 */
	void HandleBackpackChanged();

	/** 换装后重算词条和任务目标。 */
	void HandleEquipmentChanged();

	/** 发布技能背包变化。 */
	void HandleSkillsChanged();

	/** 增益变化后重建持续属性。 */
	void HandleBuffsChanged();

	/** 职业变化后更新常驻效果。 */
	void HandleProfessionsChanged();

	/** 转发任务进度变化。 */
	void HandleQuestsChanged();

	/** 转发符文提交结果。 */
	void HandleRuneResult(FGuid Id, const FText& Error);

	/** 提交消耗品词条和任务使用进度。 */
	void HandleBackpackItemUsed(ULxItemBase* UsedItem);

	/** 判断角色是否穿戴指定物品。 */
	bool HasEquippedItem(FName ItemTag) const;

	/** 统计镶嵌宝石数量。 */
	int32 CountEquippedGems(FName Gem) const;

	/** 初始化完成后再对外发布物品变化。 */
	bool bModulesReady = false;

	/** 供本组件内的换装和符文结算读取槽位，不交出背包模块。 */
	const TArray<TObjectPtr<ULxItemSlotData>>& BackpackSlots() const;

	/** 开始一次涉及背包和装备栏的批量变更。 */
	void BeginEquipmentBatch();

	/** 全部槽位就绪后统一发布。 */
	void EndEquipmentBatch();

	/** 在同一份容量计划中扣除材料并可选返还结晶。 */
	bool SpendMaterials(UObject* Source, const TArray<FLxItemQuote>& Cost, const FLxItemQuote* Reward = nullptr);

	/** 一次结算任务交付品与全部奖励。 */
	bool SettleQuest(UObject* Source, const TArray<FLxItemQuote>& Rewards, int32 Count,
		TFunctionRef<bool(FGameplayTag)> Matches);

	/** 按真实槽位验证和提交使用请求。 */
	bool UseBackpackItem(int32 SlotIndex);

	/** 服务端核对客户端看到的槽位及物品后再执行。 */
	UFUNCTION(Server, Reliable)
	void ServerUseManagedItem(int32 SlotIndex, FGameplayTag ExpectedItem);

	/** 禁止使用事件重复消费同一个物品。 */
	bool bUsingItem = false;

	/** 服务端批量添加背包物品。 */
	UFUNCTION(Server, Reliable)
	void ServerAddBackpackItems(const TArray<FLxItemQuote>& InItems);

	/** 将本地草稿提交给权威角色的技能背包。 */
	UFUNCTION(Server, Reliable)
	void ServerCommitRuneSkill(const FLxRuneSkillRecipe& Recipe, FGuid RequestId);

	/** 通知提交者封装是否成功，空错误表示成功。 */
	UFUNCTION(Client, Reliable)
	void ClientRuneSkillCommitted(FGuid RequestId, const FText& Error);

	/** 背包功能模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedBackpackModule> BackpackModule;

	/** 装备功能模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedEquipmentModule> EquipmentModule;

	/** 技能背包功能模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedSkillBackpackModule> SkillBackpackModule;

	/** Buff功能模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedBuffModule> BuffModule;

	/** 职业功能模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedProfessionModule> ProfessionModule;

	/** 任务进度功能模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedQuestModule> QuestModule;

private:


	/** 注册需要由该组件复制的 UObject 内容模块。 */
	void RegisterReplicatedModules();

	/** 角色物品管理组件是否已经初始化。 */
	bool bContentInitialized = false;
};
