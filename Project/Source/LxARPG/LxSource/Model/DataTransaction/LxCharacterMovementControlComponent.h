#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxCharacterMovementControlComponent.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxManagedControlBase;
class ULxManagedLocomotionModule;
class ULxManagedFlightModule;
class ULxManagedAirControlModule;
class ULxManagedFacingModule;
class ULxManagedNavigationModule;
class ULxManagedDisplacementModule;
class ULxPlayerMoveInputModule;

/** 独立协调角色物理移动，所有公开玩法操作经事务接口进入。 */
UCLASS(ClassGroup=(Custom), HideCategories=(Activation, Collision, Cooking, Tags, ComponentTick, ComponentReplication, AssetUserData), meta=(BlueprintSpawnableComponent, DisplayName="角色移动控制组件"))
class LXARPG_API ULxCharacterMovementControlComponent final : public ULxCharacterComponentBase
{
	GENERATED_BODY()
public:
	/** 创建每个角色独有的控制模块。 */
	ULxCharacterMovementControlComponent();
	/** 独立登记移动能力。 */
	virtual ELxCharacterFeature GetCharacterFeature() const override { return ELxCharacterFeature::MovementControl; }
	/** 绑定数据状态并记录引擎移动参数。 */
	virtual void BaseComponentInitialize() override;
	/** 复制步态、冲刺和飞行来源状态。 */
	virtual void ReadyForReplication() override;
	/** 推进朝向、步态和飞行检查。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
protected:
	/** 进入游戏时启用控制。 */
	virtual void BeginPlay() override;
	/** 退出游戏前清理输入。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 组件重新挂载时恢复绑定。 */
	virtual void OnRegister() override;
	/** 解除注册时归还物理移动控制权。 */
	virtual void OnUnregister() override;
private:
	friend class ALxPlayerCharacter;
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxManagedControlBase;
	friend class ULxManagedLocomotionModule;
	friend class ULxManagedFlightModule;
	friend class ULxManagedAirControlModule;
	friend class ULxManagedFacingModule;
	friend class ULxManagedNavigationModule;
	friend class ULxManagedDisplacementModule;

	/** 玩家移动输入接收器，独立于 AI 寻路。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxPlayerMoveInputModule> MoveInputModule;
	/** 地面行走、冲刺、移动限制与体型参数。 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category="角色|移动控制", DisplayName="地面移动")
	TObjectPtr<ULxManagedLocomotionModule> Locomotion;
	/** 飞行来源、参数和移动模式。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedFlightModule> Flight;
	/** 跳跃、离地识别。 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category="角色|移动控制", DisplayName="空中控制")
	TObjectPtr<ULxManagedAirControlModule> Air;
	/** 朝向请求、控制器视角和移动转向。 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category="角色|移动控制", DisplayName="朝向控制")
	TObjectPtr<ULxManagedFacingModule> Facing;
	/** 寻路和停止请求。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedNavigationModule> Navigation;
	/** 技能位移、击退、座位与底层运动源。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedDisplacementModule> Displacement;
	/** 原移动速度上限，卸载时还原。 */
	TOptional<float> PreviousWalkSpeed;
	/** 当前事务对象。 */
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> BoundTransaction;
	/** 模块初始化标记。 */
	bool bInitialized = false;
	/** 死亡限制已经生效。 */
	bool bDeathStop = false;
	/** 本组件曾锁定的控制器。 */
	TWeakObjectPtr<AController> LockedController;
	/** 当前角色的事务入口。 */
	ULxCharacterDataTransactionComponent* GetTransaction() const;
	/** 不依赖表现组件判断能否移动。 */
	bool IsAlive() const;
	/** 清理模块和网络状态。 */
	void Shutdown();
	/** 更新引擎速度上限。 */
	void RefreshSpeed();
	/** 按生命阶段撤销飞行和冲刺。 */
	UFUNCTION()
	void HandleLife(bool bAlive, FGameplayTag StateTag);
	/** 按配置应用及清理死亡移动限制。 */
	void ApplyLifeMovement(bool bAlive);
	/** 将本地玩家新增的朝向控制引用同步到服务端。 */
	UFUNCTION(Server, Reliable)
	void ServerAddFacingControlRequest();

	/** 将本地玩家释放的朝向控制引用和保持时间同步到服务端。 */
	UFUNCTION(Server, Reliable)
	void ServerRemoveFacingControlRequest(float InHoldDuration);

	/** 将本地玩家刷新的一次性战斗朝向保持同步到服务端。 */
	UFUNCTION(Server, Reliable)
	void ServerRefreshFacingControl(float InHoldDuration);
	/** 服务端只接收冲刺开关，不信任客户端上传速度数值。 */
	UFUNCTION(Server, Reliable, Category="角色|运动|网络", meta=(DisplayName="服务端设置冲刺"))
	void ServerSetSprintRequested(bool bRequested);
	/** 仅从本地控制者同步水平朝向。 */
	UFUNCTION(Server, Unreliable)
	void ServerMotionYaw(float Yaw);
};
