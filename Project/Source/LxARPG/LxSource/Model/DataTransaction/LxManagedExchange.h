#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"

class ULxManagedBackpackModule;

/** 在新背包内部统一校验材料、容量与奖励后一次提交。 */
namespace LxManagedExchange
{
	/** 同批扣除任务物品并放入全部奖励。 */
	bool ExchangeBackpackRewards(UObject* Owner, ULxManagedBackpackModule* Backpack,
		const TArray<FLxItemQuote>& Rewards, int32 CostCount, TFunctionRef<bool(FGameplayTag)> MatchesCost);
	/** 同批扣除符文或扩容材料。 */
	bool SpendBackpackItems(UObject* Owner, ULxManagedBackpackModule* Backpack, const TArray<FLxItemQuote>& Costs);
	/** 扣除材料并发放单项奖励。 */
	bool ExchangeBackpackItems(UObject* Owner, ULxManagedBackpackModule* Backpack,
		const TArray<FLxItemQuote>& Costs, const FLxItemQuote& Reward);
}
