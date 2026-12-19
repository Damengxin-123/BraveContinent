#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxCharacterPageWidget.generated.h"

/** 单个角色分页标记的逻辑基类，菱形图案、尺寸和间距由蓝图子类提供。 */
UCLASS(BlueprintType, Blueprintable, DisplayName="角色分页标记")
class LXARPG_API ULxCharacterPageWidget : public ULxScreenWidget
{
	GENERATED_BODY()

public:
	/** 更新对应角色的列表索引与当前选中状态，不改变角色存档。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色分页", DisplayName="设置角色分页状态")
	void SetPageState(int32 InCharacterIndex, bool bInSelected);

	/** 获取此标记对应的角色索引，从零开始。 */
	UFUNCTION(BlueprintPure, Category="主菜单|角色分页", DisplayName="获取角色分页索引")
	int32 GetCharacterIndex() const { return CharacterIndex; }

	/** 是否对应当前正在预览的角色。 */
	UFUNCTION(BlueprintPure, Category="主菜单|角色分页", DisplayName="角色分页是否选中")
	bool IsPageSelected() const { return bSelected; }

	/** 供蓝图绑定实心菱形的显隐，空心轮廓始终由蓝图显示。 */
	UFUNCTION(BlueprintPure, Category="主菜单|角色分页", DisplayName="获取角色分页填充显隐")
	ESlateVisibility GetSelectedFillVisibility() const;

protected:
	/** 状态变化时通知蓝图，可扩展选中动画及辅助提示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="主菜单|角色分页", DisplayName="角色分页状态更新")
	void ReceivePageStateChanged(int32 InCharacterIndex, bool bInSelected);

private:
	/** 此标记在当前角色列表中的索引，无绑定时为负一。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="主菜单|角色分页", DisplayName="角色索引", meta=(AllowPrivateAccess="true"))
	int32 CharacterIndex = INDEX_NONE;

	/** 当前角色使用实心标记，其余角色使用空心标记。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="主菜单|角色分页", DisplayName="当前角色", meta=(AllowPrivateAccess="true"))
	bool bSelected = false;
};
