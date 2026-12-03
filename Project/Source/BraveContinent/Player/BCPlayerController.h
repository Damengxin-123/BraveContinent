#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "BCPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class ABCCharacter;

/** 本地输入与系统窗口入口，不持有角色资源的第二份真值。 */
UCLASS(meta=(DisplayName="冒险玩家控制器"), hidecategories=(Replication, Networking, HLOD))
class BRAVECONTINENT_API ABCPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	/** 设置鼠标视角限制与默认输入尺度。 */
	ABCPlayerController();
	/** 绑定本地输入上下文与界面。 */
	virtual void BeginPlay() override;
	/** 结束时解绑全局失焦委托、输入映射和本地 UI。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 创建增强输入动作并绑定开始、完成及取消阶段。 */
	virtual void SetupInputComponent() override;
	/** 换角色时释放旧请求并把界面指向新角色。 */
	virtual void SetPawn(APawn* InPawn) override;
	/** 窗口切换和失焦共用的输入释放入口。 */
	UFUNCTION(BlueprintCallable, Category="玩家|输入", meta=(DisplayName="释放持续输入"))
	void ReleaseHeldInput();
	/** 打开或关闭角色功能面板，统一更新光标和输入模式。 */
	UFUNCTION(BlueprintCallable, Category="玩家|界面", meta=(DisplayName="切换数据面板"))
	void ToggleDataPanel();
	/** 由窗口关闭按钮调用，避免界面自行改变光标或可见性。 */
	UFUNCTION(BlueprintCallable, Category="玩家|界面", meta=(DisplayName="设置角色面板打开"))
	void SetDataPanelOpen(bool bOpen);
	/** 读取当前面板模式。 */
	UFUNCTION(BlueprintPure, Category="玩家|界面", meta=(DisplayName="数据面板是否打开"))
	bool IsDataPanelOpen() const { return bDataPanelOpen; }
private:
	/** 获取当前有效冒险角色。 */
	ABCCharacter* GetAdventureCharacter() const;
	/** 安装本控制器的输入上下文，不清理其他系统映射。 */
	void InstallInputContext();
	/** 重新绑定本地玩家 UI 与当前角色。 */
	void RefreshPlayerUI();
	/** 建立一项可被增强输入映射引用的动作。 */
	UInputAction* CreateAction(FName Name, EInputActionValueType ValueType);
	/** 将单轴按键映射到二维动作，按需换轴或反向。 */
	void MapAxis(UInputAction* Action, FKey Key, bool bYAxis, bool bNegative);
	/** 将移动轴交给运动组件。 */
	void Move(const FInputActionValue& Value);
	/** 将鼠标增量交给控制器镜头。 */
	void Look(const FInputActionValue& Value);
	/** 发起跳跃请求。 */
	void JumpStarted();
	/** 释放跳跃请求。 */
	void JumpReleased();
	/** 发起冲刺请求。 */
	void SprintStarted();
	/** 释放冲刺请求。 */
	void SprintReleased();
	/** 切换行走档位。 */
	void WalkToggled();
	/** 调整跟随镜头距离。 */
	void Zoom(const FInputActionValue& Value);
	/** 回到测试场景出生点。 */
	void ResetCharacter();
	/** 请求当前技能列表中的指定槽位，统一查找合法目标。 */
	void UseSkillSlot(int32 Index);
	/** 普通攻击快捷入口。 */
	void PrimaryAttack();
	/** 第一扩展技能快捷入口。 */
	void FirstSkill();
	/** 第二扩展技能快捷入口。 */
	void SecondSkill();
	/** 装备授予的第三扩展技能快捷入口。 */
	void ThirdSkill();
	/** 执行最近的有效交互选项。 */
	void Interact();
	/** 演示穿脱背包中的第一件主手装备。 */
	void ToggleEquipment();
	/** 演示使用第一个具有使用效果的物品。 */
	void UseConsumable();
	/** 应用失焦时清理输入，避免切回后继续冲刺。 */
	void HandleApplicationDeactivated();
	/** 本控制器创建的输入映射。 */
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;
	/** 动作引用表，保证运行时动作不被垃圾回收。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> Actions;
	/** 当前是否打开阻挡游戏操作的数据面板。 */
	bool bDataPanelOpen = false;
	/** 应用失焦委托句柄。 */
	FDelegateHandle DeactivateHandle;
};
