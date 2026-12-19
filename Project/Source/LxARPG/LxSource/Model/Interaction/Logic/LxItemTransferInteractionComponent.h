#pragma once

#include "CoreMinimal.h"
#include "LxInteractionActionComponentBase.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestRuntimeData.h"
#include "LxItemTransferInteractionComponent.generated.h"

class ALxPlayerCharacter;
struct FLxItemExchangeRecipe;

/** 物品传递完成，仅供 C++ 监听。 */
DECLARE_MULTICAST_DELEGATE(FOnLxItemTransferCompleted);

/** 物品传递交互模块，负责向玩家给予物品或从玩家背包移除物品。 */
UCLASS(Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced, DisplayName="物品传递交互模块")
class LXARPG_API ULxItemTransferInteractionComponent : public ULxInteractionActionComponentBase
{
	GENERATED_BODY()

public:
	ULxItemTransferInteractionComponent();

	/** 应用普通物品传递配置及当前节点可选的兑换配方。 */
	void ApplyConfig(const FLxItemTransferInteractionConfig& InConfig, const FLxItemExchangeRecipe* InExchangeRecipe = nullptr);

	UFUNCTION(BlueprintCallable, Category="交互|物品传递", DisplayName="获取物品传递方向")
	ELxItemTransferDirection GetItemTransferDirection() const { return ItemTransferDirection; }

	UFUNCTION(BlueprintCallable, Category="交互|物品传递", DisplayName="获取物品传递清单")
	void GetItemTransferList(TArray<FLxItemQuote>& OutItemTransferList) const;

	/** 地面物品在入口直接展示每项的名称和数量。 */
	virtual FText GetPromptText() const override;

	/** 地面拾取的提示已经包含物品名称和数量。 */
	bool IsGroundPickup() const { return bGroundPickup; }

	/** 有产出的兑换节点统一进入物品制作窗口。 */
	bool IsRecipe() const { return ExchangeReward.ItemIDTag.IsValid(); }

	/** 获取制作一份的物品及产量。 */
	FLxItemQuote GetRecipeReward() const { return ExchangeReward; }

	/** 合并原料和金币，使用同一规则计算指定角色的制作预览及服务器消耗。 */
	bool GetRecipeTotals(int32 Quantity, TArray<FLxItemQuote>& Costs, FLxItemQuote& Reward,
		const ALxPlayerCharacter* Crafter = nullptr) const;

	/** 检查范围、交互树版本和节点路径上的限制，材料不足时仍可浏览。 */
	bool IsRecipeAvailable(ULxPlayerInteractionModule* Player) const;

	/** 预览整批制作能否完成，计入消耗材料后腾出的格子。 */
	bool CanCraft(ULxPlayerInteractionModule* Player, int32 Quantity, FText& OutReason) const;

	/** 由本地玩家控制器提交制作数量和节点标识。 */
	UFUNCTION(BlueprintCallable, Category="交互|制作", DisplayName="请求制作配方")
	void RequestRecipeCraft(ULxPlayerInteractionModule* Player, int32 Quantity);

	/** 获取兑换所需的声望及当前余额，供既有物品制作界面展示。 */
	bool GetReputationQuote(const ALxPlayerCharacter* Character, int32 Quantity, FText& OutLabel, bool& bOutEnough) const;

	/** 仅在权威端重新核算配方并整批提交。 */
	bool ExecuteRecipeCraft(ULxPlayerInteractionModule* Player, int32 Quantity, FText& OutMessage);

	virtual bool CheckInteractionRequirement_Implementation(ULxPlayerInteractionModule* PlayerInteractionComponent) const override;
	virtual bool ExecuteInteraction_Implementation(ULxPlayerInteractionModule* PlayerInteractionComponent) override;

	/** 物品传递完成，仅供 C++ 监听。 */
	FOnLxItemTransferCompleted OnItemTransferCompleted;

protected:
	/** 当前仍需要传递的物品列表。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互|物品传递", DisplayName="物品传递清单")
	TArray<FLxItemQuote> ItemTransferList;

	/** 当前物品传递方向。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互|物品传递", DisplayName="物品传递方向")
	ELxItemTransferDirection ItemTransferDirection = ELxItemTransferDirection::AddToPlayer;

private:
	/** 预览和提交共用的资格、配方及库存检查。 */
	bool PrepareRecipe(ULxPlayerInteractionModule* Player, int32 Quantity, TArray<FLxItemQuote>& Costs,
		FLxItemQuote& Reward, FText& OutReason) const;

	/** 当前配方消耗的物品；普通传递时为空。 */
	TArray<FLxItemQuote> ExchangeCosts;
	/** 当前配方的产出；没有配方时保持无效。 */
	FLxItemQuote ExchangeReward;

	/** 制作资格使用的符文目录标识。 */
	FName ExchangeRequiredRune;
	/** 此配方是否允许应用制作种族天赋。 */
	bool bApplyCraftRacialDiscount = false;
	/** 使用声望兑换的机构。 */
	ELxReputationFaction ReputationFaction = ELxReputationFaction::None;
	/** 每份兑换的声望消耗。 */
	int32 ReputationCost = 0;

	/** 地面拾取成功后进入一次性完成状态。 */
	bool bGroundPickup = false;
	/** 防止背包变化事件重新进入尚未结束的拾取。 */
	bool bTransferring = false;
};
