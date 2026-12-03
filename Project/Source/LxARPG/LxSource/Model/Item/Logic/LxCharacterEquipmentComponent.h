#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Model/Content/Logic/LxCharacterContentModuleBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipmentEnum.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotEnum.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxItemSaveData.h"
#include "LxCharacterEquipmentComponent.generated.h"

class ULxItemBase;
class ULxItemSlotData;

/**
 * 角色装备组件。
 *
 * 该组件只关心新的装备物品对象 ULxEquipment：装备槽位负责接收和保存物品，
 * 组件通过 OnDataChange 通知数据中转组件，已装备物品统一从槽位读取。
 */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced, DisplayName="角色装备模块")
class LXARPG_API ULxCharacterEquipmentModule : public ULxCharacterContentModuleBase
{
	GENERATED_BODY()

public:
    /** 复制完整装备状态，客户端使用同样的强化和普通词条。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    /** 采集服务端已穿戴装备的最新快照。 */
    void SyncReplicatedEquipment();

    /** 获取全部装备槽位。 */
	TArray<TObjectPtr<ULxItemSlotData>>& GetEquipmentSlots();

    /** 判断槽位是否属于当前实际装备栏，临时存档校验槽不参与安装事务。 */
    bool OwnsEquipmentSlot(const ULxItemSlotData* Slot) const;
    /** 统一执行涉及装备栏的交换，双手武器自动将副手原实例放回背包。 */
    ELxItemSlotDropResult MoveEquipmentItem(ULxItemSlotData* Target, ULxItemSlotData* Source);
    /** 直接安装完整物品实例，替换下来的装备同样保留在背包中。 */
    bool SetEquipmentItem(ULxItemSlotData* Target, ULxItemBase* Item);
    /** 客户端接收权威快照时绕过安装事务，避免把同步误当成再次换装。 */
    bool IsRestoringEquipment() const { return bRestoringEquipment; }

	/** 整体恢复装备槽位后只广播一次变化；关闭应用时只验证，由中转组件替换现有效果。 */
	bool RestoreEquipmentSaveData(const TArray<FLxItemSlotSaveRecord>& InSlots, bool bApply = true);

	/** 装备槽位配置，每个元素表示一个装备槽可接受的装备部位类型。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, DisplayName="装备槽位配置", meta=(Categories="物品.装备"))
	TArray<FGameplayTag> EquipmentSlotsConfig;

private:
    /** 计划全部槽位结果、检查容量后一次提交，失败不改变装备和背包。 */
    bool CommitEquipmentChange(ULxItemSlotData* Target, ULxItemSlotData* Source, ULxItemBase* Item);
    /** 提交过程暂缓装备事件，所有槽位就绪后只刷新一次模型、技能和属性。 */
    bool bCommittingEquipment = false;
    /** 是否处于权威快照恢复阶段。 */
    bool bRestoringEquipment = false;
    /** 完整穿戴槽位快照，包含动态装备数据。 */
    UPROPERTY(ReplicatedUsing=OnRep_EquipmentSlots)
    TArray<FLxItemSlotSaveRecord> ReplicatedEquipmentSlots;
    /** 客户端重建装备效果并通知角色数据中转组件。 */
    UFUNCTION(Category="装备|同步", DisplayName="接收装备同步")
    void OnRep_EquipmentSlots();
	/** 初始化装备槽位并通知数据中转组件。 */
	virtual void OnModuleInitialize() override;

	/** 初始化装备槽位。 */
	void InitializeEquipmentSlots();

	/** 在没有手动配置时填充默认装备槽位。 */
	void SetDefauitEquipmentSlotsConfig();

	/** 响应任意装备槽位内容变化。 */
	UFUNCTION()
	void HandleEquipmentSlotChanged(ULxItemBase* InItemData);

	/** 装备槽位数组。 */
	UPROPERTY()
	TArray<TObjectPtr<ULxItemSlotData>> m_vEquipmentSlots;
};
