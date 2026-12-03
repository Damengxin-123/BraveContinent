#pragma once

#include "CoreMinimal.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxProfessionLevelNodeWidget.generated.h"

class ULxProfessionLevelNodeUIData;
class ULxProfessionEffectLineWidget;

/** 职业等级节点控件，可在纵向容器或 ListView 中显示单个等级及全部加成词条。 */
UCLASS(BlueprintType, Blueprintable, DisplayName="职业等级节点控件")
class LXARPG_API ULxProfessionLevelNodeWidget : public ULxUIBaseObject, public IUserObjectListEntry
{
	GENERATED_BODY()

public:
	/** ListView 设置列表项对象时刷新职业等级节点显示数据。 */
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;

	/** 直接设置等级数据，供自动高度纵向容器和原有列表视图共同使用；最后一级不显示升级经验。 */
	UFUNCTION(BlueprintCallable, Category="职业UI|等级节点", DisplayName="设置职业等级节点数据")
	void SetProfessionLevelNodeData(ULxProfessionLevelNodeUIData* InProfessionLevelNodeData, bool bInMaxLevel = false);

	/** 获取当前绑定的职业等级节点数据。 */
	UFUNCTION(BlueprintPure, Category="职业UI|等级节点", DisplayName="获取职业等级节点数据")
	ULxProfessionLevelNodeUIData* GetProfessionLevelNodeData() const { return ProfessionLevelNodeData; }

	/** 每条等级加成使用的蓝图子控件类型，字体、换行宽度和留白由该蓝图配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="职业UI|等级节点", DisplayName="加成词条控件类型")
	TSubclassOf<ULxProfessionEffectLineWidget> EffectLineWidgetClass;

	/** 当前等级或已满级状态使用的文字颜色，可在等级行蓝图默认值中调整。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="职业UI|等级节点|状态颜色", DisplayName="当前等级文字颜色")
	FLinearColor CurrentStateColor = FLinearColor::FromSRGBColor(FColor(0x43, 0x86, 0xB5));

	/** 已解锁且不是当前等级的状态文字颜色，可在等级行蓝图默认值中调整。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="职业UI|等级节点|状态颜色", DisplayName="已解锁文字颜色")
	FLinearColor UnlockedStateColor = FLinearColor::FromSRGBColor(FColor(0x60, 0x94, 0x5D));

	/** 尚未解锁的等级状态文字颜色，可在等级行蓝图默认值中调整。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="职业UI|等级节点|状态颜色", DisplayName="未解锁文字颜色")
	FLinearColor LockedStateColor = FLinearColor::FromSRGBColor(FColor(0x87, 0x77, 0x5F));

protected:
	/** 在控件完成构建后应用已绑定的数据，兼容先设置数据后添加到界面的调用顺序。 */
	virtual void NativeConstruct() override;

	/** 蓝图刷新职业等级节点显示时调用。 */
	UFUNCTION(BlueprintImplementableEvent, Category="职业UI|等级节点", DisplayName="职业等级节点显示更新")
	void OnProfessionLevelNodeUpdated(ULxProfessionLevelNodeUIData* InProfessionLevelNodeData);

private:
	/** 当前绑定的职业等级节点数据。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="职业UI|等级节点", DisplayName="职业等级节点数据")
	TObjectPtr<ULxProfessionLevelNodeUIData> ProfessionLevelNodeData = nullptr;

	/** 当前行是否为职业的最后一级，避免使用兼容缓存中的无效升级经验。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="职业UI|等级节点", DisplayName="最后一级")
	bool bMaxLevel = false;

	/** 更新等级、经验、状态和高亮，并重建自动高度的词条子控件列表。 */
	void RefreshLevelPresentation();
};
