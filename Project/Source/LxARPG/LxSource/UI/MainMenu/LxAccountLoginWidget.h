#pragma once

#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxAccountLoginWidget.generated.h"

class UButton;
class UEditableTextBox;
class UTextBlock;
class ULxAccountSyncSubsystem;

/** 登录逻辑基类，界面布局由项目蓝图承载。 */
UCLASS(Blueprintable, DisplayName="账号登录界面")
class LXARPG_API ULxAccountLoginWidget : public ULxScreenWidget
{
	GENERATED_BODY()

private:
	/** 登录服务最后报告的文本。 */
	FText LoginStatusSnapshot;
	/** 当前登录流程可再次提交。 */
	bool bCanSubmitSnapshot = false;
	/** 登录服务当前提供测试入口。 */
	bool bCanTestLoginSnapshot = false;


private:
	/** 根据账号模块当前的登录状态刷新按钮和提示。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;


protected:
	/** 绑定表单和登录状态通知。 */
	virtual void NativeConstruct() override;
	/** 界面离开后解除账号状态通知。 */
	virtual void NativeDestruct() override;

	/** 玩家输入的账号。 */
	UPROPERTY(BlueprintReadOnly, Category="登录", meta=(BindWidget, DisplayName="账号输入"))
	TObjectPtr<UEditableTextBox> AccountInput;
	/** 密码输入控件使用掩码显示，提交后清空。 */
	UPROPERTY(BlueprintReadOnly, Category="登录", meta=(BindWidget, DisplayName="密码输入"))
	TObjectPtr<UEditableTextBox> PasswordInput;
	/** 开始登录并读取角色存档。 */
	UPROPERTY(BlueprintReadOnly, Category="登录", meta=(BindWidget, DisplayName="登录按钮"))
	TObjectPtr<UButton> SignInButton;
	/** 在本机开发环境显示的测试账号登录入口。 */
	UPROPERTY(BlueprintReadOnly, Category="登录", meta=(BindWidgetOptional, DisplayName="测试登录按钮"))
	TObjectPtr<UButton> TestSignInButton;
	/** 当前登录进度或可重试错误。 */
	UPROPERTY(BlueprintReadOnly, Category="登录", meta=(BindWidget, DisplayName="登录提示"))
	TObjectPtr<UTextBlock> StatusText;

private:
	/** 读取当前表单、清空密码并提交。 */
	UFUNCTION()
	void SubmitLogin();
	/** 忽略表单内容并提交预置测试账号。 */
	UFUNCTION()
	void SubmitTestLogin();
	/** 支持在密码输入框按回车提交。 */
	UFUNCTION()
	void HandlePasswordCommitted(const FText& Text, ETextCommit::Type CommitType);
	/** 等待网络响应时避免重复提交，失败后恢复输入。 */
	void RefreshLoginStatus();
	/** 当前游戏实例的登录服务。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxAccountSyncSubsystem> Account;
};
