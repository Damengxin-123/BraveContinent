#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionOption.h"
#include "LxDialogueInteractionWidget.generated.h"

class ULxPlayerInteractionModule;
class ULxOptionViewData;
class UImage;
class UListView;
class UTextBlock;
class UTexture2D;

/** 交互对话框，显示NPC发言和ListView选项，并将条目回调提交到对应交互节点。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="交互对话框")
class LXARPG_API ULxDialogueInteractionWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 显示最新对话文本和可选项快照。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;


public:
	/** 设置共用占位头像及可复用的交互类型图标，布局仍由子蓝图负责。 */
	ULxDialogueInteractionWidget(const FObjectInitializer& ObjectInitializer);
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	/** 标题栏关闭时完整取消当前对话，而不只是隐藏窗口。 */
	virtual void CloseUIDisplay() override;

	/** 由NPC或剧情蓝图设置头像、名称和身份说明，不改变交互树。 */
	UFUNCTION(BlueprintCallable, Category="交互UI|对话展示", DisplayName="设置对话NPC介绍")
	void SetNpcPresentation(const FText& Name, const FText& Subtitle, UTexture2D* Portrait);
	/** 将真实发言、选项和NPC介绍同步到可选的蓝图布局控件。 */
	UFUNCTION(BlueprintCallable, Category="交互UI|对话展示", DisplayName="刷新对话窗口展示")
	void RefreshDialoguePresentation();
	/** 展示完成后允许子蓝图补充动画，业务导航仍使用原交互接口。 */
	UFUNCTION(BlueprintImplementableEvent, Category="交互UI|对话展示", DisplayName="对话窗口展示更新")
	void OnDialoguePresentationUpdated();

	/** 设置当前UI绑定的玩家交互组件，并监听当前交互节点和选项变化。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="设置玩家交互组件")
	void SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent);

	/** 获取当前可供玩家选择的对话选项数量。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="获取对话选项数量")
	int32 GetDialogueOptionCount() const { return CachedDialogueOptions.Num(); }

	/** 获取指定对话选项的提示文本。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="获取对话选项提示文本")
	FText GetDialogueOptionPromptText(int32 OptionIndex) const;

	/** 获取供选项列表项控件使用的显示数据，顺序与对话选项下标一致。 */
	UFUNCTION(BlueprintPure, Category="交互UI", DisplayName="获取对话框选项视图数据")
	TArray<ULxOptionViewData*> GetDialogueOptionViewData() const { return CachedDialogueOptionViewData; }

	/** 获取当前选中的显示下标；空列表时为 INDEX_NONE。 */
	UFUNCTION(BlueprintPure, Category="交互UI", DisplayName="获取当前对话框选项下标")
	int32 GetCurrentDialogueOptionIndex() const { return CurrentDialogueOptionIndex; }

	/** 蓝图选择某个选项后调用，C++会用下标找到对应选项并继续触发交互树。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="提交对话选项下标")
	void SubmitDialogueOptionIndex(int32 OptionIndex);

	/** 蓝图更新NPC发言，并用 Set List Items 将数据交给使用选项列表项控件的 ListView。 */
	UFUNCTION(BlueprintImplementableEvent, Category="交互UI", DisplayName="交互对话框更新")
	void OnDialogueInteractionUpdated(const FText& NpcDialogueText, const TArray<ULxOptionViewData*>& Options);

protected:
	/** 缩小后的NPC头像，未指定实际角色时使用项目现有图片占位。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话布局", DisplayName="NPC头像控件", meta=(BindWidgetOptional))
	TObjectPtr<UImage> DialogueNpcPortrait = nullptr;
	/** 头像下方的NPC名称。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话布局", DisplayName="NPC名称文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueNpcName = nullptr;
	/** 头像下方的身份或地区说明。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话布局", DisplayName="NPC身份文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueNpcSubtitle = nullptr;
	/** 发言区顶部的当前说话者名称。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话布局", DisplayName="当前说话者文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueSpeakerText = nullptr;
	/** 交互节点提供的真实NPC发言。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话布局", DisplayName="NPC发言文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueSpeechText = nullptr;
	/** 紧凑选项列表，多余选项仅在此区域滚动。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话布局", DisplayName="玩家对话选项列表", meta=(BindWidgetOptional))
	TObjectPtr<UListView> DialogueOptionsList = nullptr;
	/** 根据选项数量显示操作或空状态提示。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话布局", DisplayName="对话操作提示", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueHintText = nullptr;
	/** 真实NPC可通过公开接口覆盖默认名称。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互UI|NPC介绍", DisplayName="NPC显示名称")
	FText NpcDisplayName;
	/** 可由角色蓝图填写的职业或地区。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互UI|NPC介绍", DisplayName="NPC身份说明")
	FText NpcSubtitle;
	/** 临时头像软引用，后续可直接替换为NPC立绘。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互UI|NPC介绍", DisplayName="NPC头像图片")
	TSoftObjectPtr<UTexture2D> NpcPortrait;
	/** 复用入口已有的行为图标，未配置类型显示统一占位符号。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互UI|对话图标", DisplayName="对话选项类型图标")
	TMap<ELxInteractionActionType, TSoftObjectPtr<UTexture2D>> DialogueOptionIcons;
	/** 其余选项的临时统一图标；留空时显示蓝图中的默认菱形。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互UI|对话图标", DisplayName="默认对话选项图标")
	TSoftObjectPtr<UTexture2D> DefaultDialogueOptionIcon;

private:
	void BindPlayerInteractionComponent();
	void UnbindPlayerInteractionComponent();
	/** 重建条目数据及选中状态，并绑定显示下标对应的交互回调。 */
	void RebuildDialogueOptionViewData();
	/** 解除旧条目回调，避免已替换或关闭的对话选项继续触发。 */
	void InvalidateDialogueOptionCallbacks();
	/** 向蓝图发送NPC发言和当前选项数据。 */
	void BroadcastDialogueUpdated();
	void ShowDialogueInteraction(FText NpcDialogueText);
	void HideDialogueInteraction();
	void SetMouseCursorVisible(bool bInVisible);

	UFUNCTION()
	void HandleCurrentInteractionOptionsUpdated(const TArray<FLxInteractionOption>& Options);

	UFUNCTION()
	void HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType);

	UFUNCTION()
	void HandleInteractionCancelled();

	/** 当前绑定的玩家交互组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxPlayerInteractionModule> PlayerInteractionComponent = nullptr;

	/** 当前节点的子选项缓存，已过滤返回上级选项。 */
	UPROPERTY(Transient)
	TArray<FLxInteractionOption> CachedDialogueOptions;

	/** ListView使用的选项显示数据，编号对应过滤返回项后的业务选项。 */
	UPROPERTY(Transient)
	TArray<ULxOptionViewData*> CachedDialogueOptionViewData;

	/** 对话框唯一的选择编号，新选项默认选中第一项。 */
	UPROPERTY(Transient)
	int32 CurrentDialogueOptionIndex = INDEX_NONE;

	/** 当前显示的NPC发言，用于选项独立刷新时保持对话内容。 */
	UPROPERTY(Transient)
	FText CachedNpcDialogueText;
};
