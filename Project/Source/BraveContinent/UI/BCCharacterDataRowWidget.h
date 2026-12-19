#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "UI/BCCharacterPanelTypes.h"
#include "BCCharacterDataRowWidget.generated.h"

class UTextBlock;
class UButton;
class UProgressBar;

/** 一行按钮的业务意图，由根面板统一校验执行。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FBCPanelRowAction, const FBCCharacterPanelRow&, EBCPanelAction);

/** 六类面板共用的数据行；布局由蓝图子类提供。 */
UCLASS(BlueprintType, Blueprintable, meta=(DisplayName="角色面板数据行控件"))
class BRAVECONTINENT_API UBCCharacterDataRowWidget : public ULxScreenWidget
{
	GENERATED_BODY()
public:
	/** 更新展示数据，复用控件及其鼠标状态。 */
	UFUNCTION(BlueprintCallable, Category="界面|数据行", meta=(DisplayName="设置角色数据行"))
	void SetRowData(const FBCCharacterPanelRow& InData);
	/** 当前只读展示数据。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category="界面|数据行", meta=(DisplayName="当前数据行"))
	FBCCharacterPanelRow RowData;
	/** 与鼠标按钮相同的主操作入口，可供蓝图或键盘导航使用。 */
	UFUNCTION(BlueprintCallable, Category="界面|数据行", meta=(DisplayName="执行主要操作"))
	void ActivatePrimary();
	/** 与鼠标按钮相同的次操作入口。 */
	UFUNCTION(BlueprintCallable, Category="界面|数据行", meta=(DisplayName="执行次要操作"))
	void ActivateSecondary();
	/** 根面板以原生委托接收动作，不在列表行创建业务模块。 */
	FBCPanelRowAction OnAction;
protected:
	/** 控件构建时绑定按钮。 */
	virtual void NativeConstruct() override;
	/** 回收时解绑按钮和外部回调。 */
	virtual void NativeDestruct() override;
	/** 蓝图提供的标题文本。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> TitleText;
	/** 蓝图提供的详情文本。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> BodyText;
	/** 蓝图提供的主操作按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> PrimaryButton;
	/** 主操作按钮内的文本。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> PrimaryText;
	/** 蓝图提供的次操作按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> SecondaryButton;
	/** 次操作按钮内的文本。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> SecondaryText;
	/** 可选的资源或时间进度条。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> ValueProgress;
};
