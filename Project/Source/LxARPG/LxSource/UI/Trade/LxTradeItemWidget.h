#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemGridWidget.h"
#include "LxTradeItemWidget.generated.h"

class UImage;
class UTextBlock;
class ULxItemSlotData;

/** 商品卡片复用原物品格子的拖放与快捷操作，外观由专属子蓝图提供。 */
UCLASS(Blueprintable, BlueprintType, meta=(DisplayName="交易商品卡片", Category="交易UI"))
class LXARPG_API ULxTradeItemWidget : public ULxItemGridWidget
{
	GENERATED_BODY()
public:
	/** 列表复用后更新商品图标、名称和件数，价格仅由右侧详情显示。 */
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
	/** 首次构造时更新已绑定的真实商品。 */
	virtual void NativeConstruct() override;
protected:
	/** 商品图标，保留卡片上的拖拽命中区域。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|商品卡片", DisplayName="商品图标", meta=(BindWidgetOptional))
	TObjectPtr<UImage> GoodsIcon = nullptr;
	/** 商品完整名称的单行省略显示。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|商品卡片", DisplayName="商品名称", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> GoodsName = nullptr;
	/** 兼容旧布局的价格控件，刷新时折叠，避免卡片重复显示详情价格。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|商品卡片", DisplayName="商品价格", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> GoodsPrice = nullptr;
	/** 商品组数量，单件商品不重复显示数量。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|商品卡片", DisplayName="商品组数量", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> GoodsCount = nullptr;
private:
	/** 列表正在显示的真实槽位，不创建替代物品。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxItemSlotData> GoodsSlot = nullptr;
	/** 同步可选控件，清空列表项时同时清除旧显示。 */
	void RefreshGoodsCard();
};
