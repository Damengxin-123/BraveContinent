#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LxItemUIData.generated.h"

class ULxItemSlotData;
class ULxUIBaseObject;

/**
 * TileView 物品格子数据。
 *
 * 由背包、装备、快捷栏等容器创建后传给 TileView，
 * 每个对象对应一个格子需要显示和交互的槽位数据。
 */
UCLASS(BlueprintType, DisplayName="UI数据|物品格子数据")
class LXARPG_API ULxItemUIData : public UObject
{
	GENERATED_BODY()

public:
	/** 当前格子关联的槽位数据。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="物品格子数据|槽位数据")
	TObjectPtr<ULxItemSlotData> m_pSlotData = nullptr;

	/** 格子所属业务窗口，虚拟列表复用格子时同步更新快捷操作接收者。 */
	UPROPERTY(BlueprintReadWrite, Category="物品格子数据|操作", meta=(DisplayName="所属物品窗口"))
	TWeakObjectPtr<ULxUIBaseObject> ItemOwnerWindow;

	/** 宝箱格子仍未公开物品。 */
	UPROPERTY(BlueprintReadOnly, Category="物品格子数据|宝箱", DisplayName="等待搜索")
	bool bAwaitingChestSearch = false;

	/** 当前搜索顺序中正在查看的格子。 */
	UPROPERTY(BlueprintReadOnly, Category="物品格子数据|宝箱", DisplayName="正在搜索")
	bool bCurrentChestSearch = false;
};
