#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfiles.h"
#include "LxCharacterEntryWidget.generated.h"

class ULxCharacterPanelWidget;

/** 角色列表条目的数据与选中反馈；头像和字段位置由子蓝图布局。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="角色存档条目")
class LXARPG_API ULxCharacterEntryWidget : public ULxScreenWidget
{
	GENERATED_BODY()
public:
	/** 同步真实档案数据，当前使用与列表选中分别显示。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色条目", DisplayName="更新角色条目")
	void SetEntry(ULxCharacterPanelWidget* Owner, const FLxSaveProfile& Profile, FText Race, bool bSelected, bool bCurrent);
	/** 仅改变窗口内待选身份，不直接切换主菜单。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色条目", DisplayName="选中此角色条目")
	void SelectEntry();
	/** 子蓝图可接收刷新，追加自定义头像。 */
	UFUNCTION(BlueprintImplementableEvent, Category="主菜单|角色条目", DisplayName="角色条目已更新")
	void ReceiveEntryChanged();
	/** 当前条目的稳定角色身份。 */
	UPROPERTY(BlueprintReadOnly, Category="主菜单|角色条目", DisplayName="角色身份")
	FGuid CharacterID;
protected:
	/** 连接蓝图条目按钮。 */
	virtual void NativeConstruct() override;
private:
	/** 弱引用列表宿主，避免互相保持生命周期。 */
	TWeakObjectPtr<ULxCharacterPanelWidget> Panel;
};
