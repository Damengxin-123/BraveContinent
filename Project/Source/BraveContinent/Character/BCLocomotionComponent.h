#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BCCharacterTypes.h"
#include "BCLocomotionComponent.generated.h"

class ABCCharacter;
class UBCCharacterDefinition;

/** 输入与运动执行之间的边界，可由玩家或后续 AI 调用。 */
UCLASS(ClassGroup=("角色"), meta=(BlueprintSpawnableComponent, DisplayName="角色运动组件"))
class BRAVECONTINENT_API UBCLocomotionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	/** 设置运动更新组。 */
	UBCLocomotionComponent();
	/** 按角色定义初始化运动参数，米仅在引擎边界转厘米。 */
	void Initialize(ABCCharacter* InCharacter, const UBCCharacterDefinition* InDefinition);
	/** 每帧执行意图、步态约束与体力结算。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** 接收二维移动意图，X 向右，Y 向前。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="设置移动输入"))
	void SetMoveInput(FVector2D Value);
	/** AI 或脚本提供世界方向；方向向量无单位，不重复转换厘米。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="设置世界移动方向"))
	void SetWorldMoveInput(FVector Direction);
	/** 本地玩家视角输入统一经过运动控制入口。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="设置视角输入"))
	void HandleLookInput(FVector2D Value);
	/** 请求冲刺，是否实际冲刺由体力及落地状态决定。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="设置冲刺请求"))
	void SetSprintRequested(bool bRequested) { bSprintRequested = bRequested; }
	/** 切换步行与默认跑步。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="切换步行"))
	void ToggleWalking() { bWalkRequested = !bWalkRequested; }
	/** 处理跳跃开始与结束，拒绝空中重复扣体力。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="设置跳跃输入"))
	void HandleJump(bool bPressed);
	/** 换角色、窗口和失焦时释放所有持续请求。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="释放运动输入"))
	void ReleaseInput();
	/** 按真实速度和运动模式生成展示状态。 */
	void FillSnapshot(FBCCharacterSnapshot& Snapshot) const;
private:
	/** 当前执行运动的角色。 */
	UPROPERTY(Transient)
	TObjectPtr<ABCCharacter> Character;
	/** 当前共享运动定义。 */
	UPROPERTY(Transient)
	TObjectPtr<const UBCCharacterDefinition> Definition;
	/** 本帧持续移动意图。 */
	FVector2D MoveInput = FVector2D::ZeroVector;
	/** 来自 AI 的世界方向意图。 */
	FVector WorldMoveInput = FVector::ZeroVector;
	/** 当前输入是否使用世界方向。 */
	bool bWorldInput = false;
	/** 按住冲刺的请求。 */
	bool bSprintRequested = false;
	/** 用户选择步行档位。 */
	bool bWalkRequested = false;
	/** 当前是否实际冲刺。 */
	bool bSprinting = false;
	/** 体力耗尽后的恢复滞回，避免零体力附近抖动。 */
	bool bExhausted = false;
};
