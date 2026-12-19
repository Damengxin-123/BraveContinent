#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Chat/DataType/LxChatTypes.h"
#include "LxChatWidget.generated.h"

class ULxPlayerChatComponent;
class ULxUITextData;

/** 聊天界面逻辑类型，只负责把聊天消息转换为列表可用的文本数据。 */
UCLASS(Blueprintable, DisplayName="聊天界面")
class LXARPG_API ULxChatWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** 打开聊天并把输入焦点放到消息框。 */
	bool BeginChatInput();
	/** 消息输入框是否正在接收键盘输入。 */
	bool HasChatInputFocus() const;
	/** 主动发言期间需要由布局管理器保留鼠标。 */
	bool IsComposing() const { return bComposing || HasChatInputFocus(); }
	/** 收起聊天并释放聊天输入焦点。 */
	UFUNCTION(BlueprintCallable, Category="聊天界面|布局", DisplayName="关闭聊天")
	void CloseChat();

	/** 设置当前聊天界面绑定的玩家聊天组件。 */
	UFUNCTION(BlueprintCallable, Category="聊天界面", DisplayName="设置玩家聊天组件")
	void SetPlayerChatComponent(ULxPlayerChatComponent* InPlayerChatComponent);

	/** 由聊天输入框调用，按当前拥有者玩家控制器的玩家名发送聊天内容。 */
	UFUNCTION(BlueprintCallable, Category="聊天界面|玩家发言", DisplayName="发送聊天输入文本")
	bool SendChatInputText(const FText& InMessageText);

	/** 由聊天输入框调用，提交玩家聊天内容。 */
	UFUNCTION(BlueprintCallable, Category="聊天界面|玩家发言", DisplayName="提交玩家聊天内容")
	void SubmitPlayerChatMessage(const FText& InMessageText);

	/** 向聊天框添加一条本地系统发言。 */
	UFUNCTION(BlueprintCallable, Category="聊天界面|本地消息", DisplayName="添加本地系统发言")
	void AddLocalSystemMessage(const FText& InMessageText);

	/** 向聊天框添加一条本地调试信息。 */
	UFUNCTION(BlueprintCallable, Category="聊天界面|本地消息", DisplayName="添加本地调试信息")
	void AddLocalDebugMessage(const FText& InMessageText);

	/** 清空聊天界面和聊天组件中的本地消息。 */
	UFUNCTION(BlueprintCallable, Category="聊天界面|本地消息", DisplayName="清空本地聊天消息")
	void ClearLocalChatMessages();

	/** 获取当前已经转换好的聊天列表数据。 */
	UFUNCTION(BlueprintPure, Category="聊天界面|显示数据", DisplayName="获取聊天文本数据列表")
	TArray<ULxUITextData*> GetChatMessageUIDataList() const { return ChatMessageUIDataList; }

	/** 聊天消息列表刷新时调用，蓝图中负责更新 ListView。 */
	UFUNCTION(BlueprintImplementableEvent, Category="聊天界面|显示数据", DisplayName="聊天消息列表更新")
	void OnChatMessageListUpdated(const TArray<ULxUITextData*>& InChatMessageUIDataList);

	/** 新增一条聊天消息时调用，蓝图可用于滚动到底部。 */
	UFUNCTION(BlueprintImplementableEvent, Category="聊天界面|显示数据", DisplayName="聊天消息新增")
	void OnChatMessageAdded(ULxUITextData* ChatMessageUIData);

protected:
	/** 只在聊天可见时构造文本行并通知列表。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 玩家发言使用的富文本样式标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="聊天界面|文本样式", DisplayName="玩家发言样式标签", meta=(Categories="文本样式"))
	FGameplayTag PlayerMessageStyleIDTag;

	/** 系统发言使用的富文本样式标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="聊天界面|文本样式", DisplayName="系统发言样式标签", meta=(Categories="文本样式"))
	FGameplayTag SystemMessageStyleIDTag;

	/** 调试信息使用的富文本样式标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="聊天界面|文本样式", DisplayName="调试信息样式标签", meta=(Categories="文本样式"))
	FGameplayTag DebugMessageStyleIDTag;

private:
	/** 新消息或发送成功后，重新计时并在阅读时间结束后收起。 */
	void RestartMessageTimeout();
	/** 阅读计时结束时避开正在编辑的输入框。 */
	void HandleMessageTimeout();
	/** 玩家是否主动打开了发言模式。 */
	bool bComposing = false;
	/** 聊天自动收起计时器。 */
	FTimerHandle MessageTimeout;

	/** 处理聊天组件广播的单条新消息。 */
	UFUNCTION()
	void HandleChatMessageReceived(const FLxChatMessageData& InMessageData);

	/** 处理聊天组件广播的消息列表变化。 */
	UFUNCTION()
	void HandleChatMessageListChanged(const TArray<FLxChatMessageData>& InMessageList);

	/** 尝试从拥有者玩家控制器绑定聊天组件。 */
	void BindOwningPlayerChatComponent();

	/** 解除当前聊天组件事件绑定。 */
	void UnbindPlayerChatComponent();

	/** 从聊天组件刷新完整文本数据列表。 */
	void RefreshChatMessageList();

	/** 将聊天消息转换为可直接装入 ListView 的文本数据。 */
	ULxUITextData* BuildChatMessageUIData(const FLxChatMessageData& InMessageData, bool bInIsDarkColor);

	/** 构造聊天消息最终显示文本。 */
	FText BuildChatDisplayText(const FLxChatMessageData& InMessageData) const;

	/** 根据消息来源返回对应样式标签。 */
	FGameplayTag GetMessageStyleIDTag(ELxChatMessageSourceType InSourceType) const;

private:
	/** 聊天组件最后发布的完整消息列表。 */
	UPROPERTY(Transient)
	TArray<FLxChatMessageData> MessageSnapshot;
	/** 合并隐藏期间的新增提示，恢复显示时滚动到最后。 */
	bool bHasNewMessage = false;

	/** 当前绑定的玩家聊天组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxPlayerChatComponent> PlayerChatComponent = nullptr;

	/** 当前聊天列表视图可直接使用的文本数据。 */
	UPROPERTY(Transient)
	TArray<ULxUITextData*> ChatMessageUIDataList;
};
