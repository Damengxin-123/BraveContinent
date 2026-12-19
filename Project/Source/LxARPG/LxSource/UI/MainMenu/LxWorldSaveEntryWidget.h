#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfiles.h"
#include "LxWorldSaveEntryWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
class ULxMainMenuWidget;

/** 地图存档卡片逻辑；缩略图、字段布局和基础画刷由蓝图子类提供。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="地图存档条目逻辑")
class LXARPG_API ULxWorldSaveEntryWidget : public ULxScreenWidget
{
	GENERATED_BODY()
public:
	/** 按稳定地图身份同步摘要和选中状态，不读取角色档案。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|条目", DisplayName="设置地图存档条目")
	void SetSaveProfile(ULxMainMenuWidget* InMenu, const FLxSaveProfile& InProfile, bool bSelected);
	/** 获取条目对应的地图身份，供列表复用和蓝图交互使用。 */
	UFUNCTION(BlueprintPure, Category="存档界面|条目", DisplayName="获取地图存档身份")
	FGuid GetWorldID() const { return Profile.ID; }
	/** 选中状态改变后通知蓝图，可扩展声音或动画，默认同步整行背景和边框颜色。 */
	UFUNCTION(BlueprintImplementableEvent, Category="存档界面|条目", DisplayName="地图存档条目已更新")
	void ReceiveSaveProfileChanged(bool bSelected);

protected:
	/** 绑定蓝图按钮，重复构造时不追加点击回调。 */
	virtual void NativeConstruct() override;
	/** 释放按钮回调，允许列表条目安全复用。 */
	virtual void NativeDestruct() override;
	/** 蓝图提供的透明点击区域。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="存档选择按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> SelectButton;
	/** 蓝图提供的整行卡片底板，选中时同步背景填充和描边颜色。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="存档卡片边框", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> ItemBorder;
	/** 蓝图提供的名称文字。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="存档名称文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;
	/** 蓝图提供的累计时长文字。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="游玩总时长文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> PlaytimeText;
	/** 蓝图提供的最近游玩文字。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="最后游玩时间文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LastPlayedText;
	/** 蓝图提供的创建时间文字。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="创建时间文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CreatedText;
	/** 未选中条目的金灰描边颜色，可在蓝图默认值中修改。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="存档界面|外观", DisplayName="普通描边颜色")
	FLinearColor NormalOutlineColor = FLinearColor::FromSRGBColor(FColor(206, 190, 159));
	/** 选中条目的金色描边，描边宽度沿用设计器。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="存档界面|外观", DisplayName="选中描边颜色")
	FLinearColor SelectedOutlineColor = FLinearColor::FromSRGBColor(FColor(195, 155, 80));
	/** 未选中卡片使用与窗口一致的米白背景，可在蓝图默认值中调整。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="存档界面|外观", DisplayName="普通背景颜色")
	FLinearColor NormalBackgroundColor = FLinearColor::FromSRGBColor(FColor(251, 248, 239));
	/** 选中卡片整行填充淡金色，使当前选择明显区别于其他存档。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="存档界面|外观", DisplayName="选中背景颜色")
	FLinearColor SelectedBackgroundColor = FLinearColor::FromSRGBColor(FColor(255, 232, 176));

private:
	/** 将条目点击转发到主菜单已有的地图选择流程。 */
	UFUNCTION(Category="存档界面|条目", DisplayName="处理存档条目点击")
	void HandleSelected();
	/** 当前条目的只读摘要缓存。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="存档界面|条目", DisplayName="地图存档摘要", meta=(AllowPrivateAccess="true"))
	FLxSaveProfile Profile;
	/** 主菜单拥有条目，弱引用避免互相持有。 */
	TWeakObjectPtr<ULxMainMenuWidget> Menu;
};
