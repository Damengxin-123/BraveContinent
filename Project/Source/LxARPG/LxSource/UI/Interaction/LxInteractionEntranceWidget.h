#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionOption.h"
#include "LxInteractionEntranceWidget.generated.h"

class ULxPlayerInteractionModule;
class ULxOptionViewData;
class ULxPlayerSettingsSubsystem;
class UListView;
class USizeBox;
class UTexture2D;

/** 交互入口UI，负责显示可交互入口选项，并把触发输入提交到当前选中的入口选项。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="交互入口UI")
class LXARPG_API ULxInteractionEntranceWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 可见时从最新入口选项生成蓝图列表。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 当前交互模块发布的原始入口选项。 */
	UPROPERTY(Transient)
	TArray<FLxInteractionOption> EntranceSnapshot;


public:
	/** 默认图标仅保存软引用，具体布局和默认值仍可由子蓝图调整。 */
	ULxInteractionEntranceWidget(const FObjectInitializer& ObjectInitializer);

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual bool HandleInputEvent(ELxInputActionID InputID, const FLxInputValue& Value) override;

	/** 设置当前UI使用的玩家交互组件，并刷新入口选项。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="设置玩家交互组件")
	void SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent);

	/** 获取当前缓存的入口选项数量。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="获取入口选项数量")
	int32 GetEntranceOptionCount() const { return CachedEntranceOptions.Num(); }

	/** 获取指定入口选项的提示文本。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="获取入口选项提示文本")
	FText GetEntranceOptionPromptText(int32 OptionIndex) const;

	/** 获取当前选中的入口选项下标；没有选项时为 INDEX_NONE。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="获取当前入口选项下标")
	int32 GetCurrentEntranceOptionIndex() const { return CurrentEntranceOptionIndex; }

	/** 获取当前入口选项视图数据，供蓝图 ListView 设置列表项。 */
	UFUNCTION(BlueprintPure, Category="交互UI", DisplayName="获取入口选项视图数据")
	TArray<ULxOptionViewData*> GetEntranceOptionViewData() const { return CachedEntranceOptions; }

	/** 按指定下标提交入口选项，触发后续交互逻辑。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="提交入口选项下标")
	void SubmitEntranceOptionIndex(int32 OptionIndex);

	/** 提交当前选中的入口选项。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="提交当前入口选项")
	void SubmitCurrentEntranceOption();

	/** 根据鼠标滚轮值切换选项；负值选下一项，正值选上一项，到首尾停止。 */
	UFUNCTION(BlueprintCallable, Category="交互UI", DisplayName="滚动入口选项")
	void ScrollEntrancePromptTexts(float MouseWheelValue);

	/** 入口选项或选择编号更新时发送新数据；蓝图用 Set List Items 刷新单个 ListView。 */
	UFUNCTION(BlueprintImplementableEvent, Category="交互UI", DisplayName="入口选项视图数据更新")
	void OnEntranceOptionViewDataUpdated(const TArray<ULxOptionViewData*>& Options);

	/** 交互触发键按下后调用；默认提交当前入口选项，蓝图可重写。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互UI", DisplayName="交互触发键按下")
	void HandleInteractionTriggerKeyPressed();
	virtual void HandleInteractionTriggerKeyPressed_Implementation();

protected:
	/** 独立的新入口列表，旧蓝图事件仍可更新折叠的兼容布局。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|布局", DisplayName="交互入口列表", meta=(BindWidgetOptional))
	TObjectPtr<UListView> EntranceListView = nullptr;

	/** 按真实选项数量限制列表高度，最多显示八行；宽度由子蓝图统一设置。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|布局", DisplayName="交互入口列表尺寸", meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> EntranceListSize = nullptr;

	/** 节点未指定图标时按交互类型回退，不以物品外观替代交互行为图标。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互UI|图标", DisplayName="交互类型默认图标")
	TMap<ELxInteractionActionType, TSoftObjectPtr<UTexture2D>> DefaultInteractionIcons;

	/** 增加物品到玩家的拾取行为固定使用此图标，覆盖节点配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="交互UI|图标", DisplayName="统一拾取图标")
	TSoftObjectPtr<UTexture2D> UnifiedPickupIcon;

	/** 入口UI监听的交互触发输入。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互UI", DisplayName="交互触发输入")
	ELxInputActionID InteractionTriggerInputActionID = ELxInputActionID::InteractionInteract;

private:
	void BindPlayerInteractionComponent();
	void UnbindPlayerInteractionComponent();
	/** 创建包含显示状态和编号回调的入口选项数据。 */
	ULxOptionViewData* CreateEntranceOptionViewData(const FText& Text, const TSoftObjectPtr<UTexture2D>& Icon,
		int32 OptionIndex, ELxInteractionEmphasis Emphasis);
	/** 根据真实功能方向选择统一拾取图标，其余优先节点配置，再按类型回退。 */
	TSoftObjectPtr<UTexture2D> ResolveEntranceOptionIcon(const FLxInteractionOption& Option) const;
	/** 从已生效玩家设置或真实输入表读取当前交互触发键文字。 */
	FText GetInteractionTriggerKeyText() const;
	/** 监听实际生效设置，不读取尚未应用的设置窗口草稿。 */
	void BindInputSettings();
	/** 卸载入口控件时解除输入设置通知。 */
	void UnbindInputSettings();
	/** 改键成功后保留当前选项并刷新按键标识。 */
	void HandleInputSettingsChanged();
	/** 解除旧数据的回调，避免列表重建后旧条目触发同编号的新选项。 */
	void InvalidateEntranceOptionCallbacks();
	/** 按当前编号重建显示数据，让 ListView 重新绑定条目并刷新选中效果。 */
	void RefreshEntranceOptionSelection();
	/** 把当前视图数据发送给蓝图。 */
	void BroadcastEntranceOptionViewDataUpdated();
    /** 将当前选中的农田入口标在对应地块上。 */
    void RefreshGardenMarker();
    /** 本地玩家复用的地块提示组件。 */
    UPROPERTY(Transient) TObjectPtr<class UWidgetComponent> GardenMarker;
    void UpdateEntranceVisibilityAndInputRegistration();
	bool ShouldShowEntrance() const;

	/** 交互进入导航或功能阶段后，立即同步入口提示及输入监听。 */
	UFUNCTION()
	void HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType);

	/** 当前交互结束后，根据最新候选入口恢复提示及输入监听。 */
	UFUNCTION()
	void HandleInteractionCancelled();

	UFUNCTION()
	void HandleEntranceOptionsUpdated(const TArray<FLxInteractionOption>& Options);

	/** 当前绑定的玩家交互组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxPlayerInteractionModule> PlayerInteractionComponent = nullptr;

	/** 当前监听的玩家设置实例，弱引用避免跨地图持有旧实例。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<ULxPlayerSettingsSubsystem> PlayerSettings;

	/** 当前入口列表的显示数据；真实交互选项由玩家交互模块维护。 */
	UPROPERTY(Transient)
	TArray<ULxOptionViewData*> CachedEntranceOptions;

	/** 入口UI唯一的选择状态，以列表序号记录。 */
	UPROPERTY(Transient)
	int32 CurrentEntranceOptionIndex = INDEX_NONE;

	bool bIsInteractionInputRegistered = false;
};
