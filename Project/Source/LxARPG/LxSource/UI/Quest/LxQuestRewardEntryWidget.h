#pragma once

#include "CoreMinimal.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxItemRarityType.h"
#include "LxQuestRewardEntryWidget.generated.h"

class UTexture2D;

/** 任务配置中的只读物品奖励，不代表玩家背包物品或已生成的装备实例。 */
UCLASS(BlueprintType, meta=(DisplayName="任务奖励显示数据", Category="任务UI|奖励"))
class LXARPG_API ULxQuestRewardViewData : public UObject
{
	GENERATED_BODY()

public:
	/** 从真实奖励引用解析静态名称、图标和稀有度显示，不创建物品或执行发奖。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|奖励", DisplayName="设置任务奖励显示数据", meta=(Categories="物品"))
	void SetRewardData(FGameplayTag InItemIDTag, int32 InItemCount);

	/** 任务配置中声明的奖励物品标签。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="奖励物品ID", meta=(Categories="物品"))
	FGameplayTag ItemIDTag;

	/** 任务配置中声明的奖励数量，不由界面修改角色持有数量。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="奖励物品数量")
	int32 ItemCount = 0;

	/** 从物品静态配置取得的名称；配置缺失时使用标签末段作为提示。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="奖励物品名称")
	FText ItemDisplayName;

	/** 从物品静态配置载入的真实图标，未配置时为空。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="奖励物品图标")
	TObjectPtr<UTexture2D> ItemIcon = nullptr;

	/** 物品静态配置中的稀有度，不生成随机装备实例来计算奖励品质。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="奖励物品稀有度")
	ELxItemRarityType ItemRarity = ELxItemRarityType::None;

	/** 来自项目稀有度可视化表的标记颜色，配置不可用时使用中性灰。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="奖励稀有度颜色")
	FLinearColor RarityColor = FLinearColor::FromSRGBColor(FColor(0xA6, 0x9B, 0x86));

	/** 是否找到了奖励物品的真实静态配置。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="奖励物品配置有效")
	bool bHasItemDefinition = false;
};

/** 任务奖励的只读列表条目，子类蓝图负责图标、数量及品质线布局。 */
UCLASS(BlueprintType, Blueprintable, meta=(DisplayName="任务奖励条目控件", Category="任务UI|奖励"))
class LXARPG_API ULxQuestRewardEntryWidget : public ULxScreenWidget, public IUserObjectListEntry
{
	GENERATED_BODY()

public:
	/** 接收任务奖励显示对象并更新实际图像和文本。 */
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;

	/** 虚拟列表复用条目前清除旧奖励数据。 */
	virtual void NativeOnEntryReleased() override;

	/** 奖励仅用于预览，不参与列表选择或物品操作。 */
	virtual bool IsListItemSelectable() const override { return false; }

	/** 获取当前只读奖励，供子类蓝图补充说明或表现。 */
	UFUNCTION(BlueprintPure, Category="任务UI|奖励", DisplayName="获取任务奖励显示数据")
	ULxQuestRewardViewData* GetRewardData() const { return RewardData; }

	/** 按当前奖励数据刷新蓝图中的可选显示控件，不修改字体和布局。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|奖励", DisplayName="刷新任务奖励条目")
	void RefreshRewardPresentation();

protected:
	/** 控件重建后恢复当前奖励图标、文字和品质线。 */
	virtual void NativeConstruct() override;

	/** 子类蓝图可扩展只读奖励表现，不承担创建物品或发奖逻辑。 */
	UFUNCTION(BlueprintImplementableEvent, Category="任务UI|奖励", DisplayName="任务奖励条目已更新")
	void OnRewardDataUpdated(ULxQuestRewardViewData* InRewardData);

private:
	/** 当前绑定的只读奖励对象，由任务奖励列表保持数据生命周期。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|奖励", DisplayName="当前任务奖励", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxQuestRewardViewData> RewardData = nullptr;
};
