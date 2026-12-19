#pragma once
#include "LxRoleSaveParticipant.h"
#include "LxManagedItemModuleBase.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxShortcutSaveData.h"
#include "LxManagedItemSaveModule.generated.h"

struct FLxCharacterSaveRecord;
class ULxItemSlotData;

/** 管理物品存档、旧槽位迁移和快捷栏实例重新绑定。 */
UCLASS(DisplayName="物品存档模块")
class ULxManagedItemSaveModule : public ULxManagedItemModuleBase, public ILxRoleSaveParticipant
{
	GENERATED_BODY()
public:
	/** 采集本角色的物品和进度。 */
	virtual bool CapturePart(FLxCharacterSaveRecord& Record) const override;
	/** 校验全部记录后按来源顺序恢复。 */
	virtual bool ValidatePart(const FLxCharacterSaveRecord& Record) override { return Restore(&Record, false); }
	/** 应用已通过整体验证的物品快照。 */
	virtual bool ApplyPart(const FLxCharacterSaveRecord& Record) override { return Restore(&Record, true); }
private:
	/** 执行一致的装备迁移和物品存档预检，按需提交。 */
	bool Restore(const FLxCharacterSaveRecord* Record, bool bApply);
public:
	/** 项目提供十个快捷键，对应索引零至九。 */
	static constexpr int32 ShortcutSlotCount = 10;

	/** 获取角色持有的快捷槽；重建界面不会丢失物品引用，非法索引返回空。 */
	UFUNCTION(BlueprintCallable, Category="角色|快捷栏", DisplayName="获取玩家快捷栏槽位")
	ULxItemSlotData* GetShortcutSlot(int32 ShortcutIndex);

    /** 本地快捷栏属于玩家界面偏好，联机回传时单独采集其当前绑定。 */
    void CaptureLANShortcuts(TArray<FLxShortcutSaveRecord>& Records) const { CaptureShortcutSaveData(Records); }
    /** 等待来源物品同步后恢复快捷栏，不创建物品或授予技能。 */
    bool RestoreLANShortcuts(const TArray<FLxShortcutSaveRecord>& Records);
	/** 根据物品实例当前所在容器导出快捷格索引，不保存运行时对象。 */
	void CaptureShortcutSaveData(TArray<FLxShortcutSaveRecord>& OutRecords) const;
	/** 在替换背包前校验快捷栏记录结构，防止坏档部分恢复。 */
	static bool ValidateShortcutSaveData(const TArray<FLxShortcutSaveRecord>& Records);
	/** 内容模块恢复后重新绑定现有实例，缺失物品安全清空。 */
	void RestoreShortcutSaveData(const TArray<FLxShortcutSaveRecord>& Records);
	/** 快捷槽由角色持有，界面只负责展示和使用同一份引用。 */
	UPROPERTY(Transient, VisibleAnywhere, Category="角色|快捷栏", DisplayName="玩家快捷栏槽位")
	TArray<TObjectPtr<ULxItemSlotData>> ShortcutSlots;
};
