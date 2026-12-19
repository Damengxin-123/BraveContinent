#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "Character/BCCharacterTypes.h"
#include "BCStatusWidget.generated.h"

class ABCCharacter;
class UTextBlock;
class UProgressBar;
class UBorder;

/** 简易数据显示界面；C++ 绑定业务，蓝图子类只布置可选控件。 */
UCLASS(Blueprintable, meta=(DisplayName="角色数据界面"))
class BRAVECONTINENT_API UBCStatusWidget : public ULxScreenWidget
{
	GENERATED_BODY()

private:
	/** 用事件保存的角色状态快照更新原型 HUD。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

public:
	/** 先解绑旧角色，再绑定新角色并立即查询一次快照。 */
	UFUNCTION(BlueprintCallable, Category="界面|角色数据", meta=(DisplayName="绑定角色"))
	void BindCharacter(ABCCharacter* InCharacter);
	/** 统一切换详情显示，不直接改变业务状态。 */
	UFUNCTION(BlueprintCallable, Category="界面|角色数据", meta=(DisplayName="设置详情面板显示"))
	void SetDetailsVisible(bool bVisible);
	/** 角色的最后一次展示快照，不作为业务写入入口。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category="界面|角色数据", meta=(DisplayName="当前快照"))
	FBCCharacterSnapshot CurrentSnapshot;
	/** 通知蓝图追加自己的视觉表现。 */
	UFUNCTION(BlueprintImplementableEvent, Category="界面|事件", meta=(DisplayName="角色数据显示更新"))
	void OnSnapshotPresented(const FBCCharacterSnapshot& Snapshot);
protected:
	/** 构建时同步初始显示状态。 */
	virtual void NativeConstruct() override;
	/** 销毁时精确解绑旧角色，避免重复回调。 */
	virtual void NativeDestruct() override;
	/** 蓝图中的角色名称。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;
	/** 蓝图中的资源数值。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ResourceText;
	/** 蓝图中的运动和体力状态。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> MotionText;
	/** 蓝图中的坐标及速度详情。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailText;
	/** 详情面板的蓝图底板，随详情文字一起显示。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UBorder> DetailBackground;
	/** 蓝图中的按键说明。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HelpText;
	/** 蓝图中的生命条。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;
	/** 蓝图中的法力条。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> ManaBar;
	/** 蓝图中的体力条。 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> StaminaBar;
private:
	/** 处理已提交数据并通知蓝图，不自行模拟资源变化。 */
	void PresentSnapshot(const FBCCharacterSnapshot& Snapshot);
	/** 被观察角色的弱引用。 */
	TWeakObjectPtr<ABCCharacter> ObservedCharacter;
	/** 仅属于本界面的快照订阅句柄。 */
	FDelegateHandle SnapshotHandle;
	/** 详情模式显示状态。 */
	bool bDetailsVisible = false;
};
