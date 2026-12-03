#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCCharacterAttackComponent.generated.h"

class ABCCharacter;
class UBCSkillDefinition;

/** 施法表现事件，不负责实际扣血。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBCCastStarted, UBCSkillDefinition*, Skill, FGuid, CastId);
/** 完整承伤结果事件。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBCDamageApplied, const FBCDamageResult&, Result);

/** 共用攻击执行层，玩家和怪物都经技能拥有权、消耗、目标及施法身份校验。 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=("角色"), meta=(BlueprintSpawnableComponent, DisplayName="角色攻击组件"))
class BRAVECONTINENT_API UBCCharacterAttackComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	/** 启用施法状态与冷却推进。 */
	UBCCharacterAttackComponent();
	/** 初始化所属角色。 */
	void Initialize(ABCCharacter* InCharacter) { Character = InCharacter; }
	/** 推进施法并取消失去资格的请求。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** 清理未完成施法。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 开始一次施法，返回的句柄就是本次施法标识。 */
	UFUNCTION(BlueprintCallable, Category="角色|攻击", meta=(DisplayName="尝试释放技能"))
	FBCOperationResult TryStartSkill(UBCSkillDefinition* Skill, ABCCharacter* Target);
	/** 动画调用时必须传入开始事件中的原始施法标识。 */
	UFUNCTION(BlueprintCallable, Category="角色|攻击", meta=(DisplayName="提交技能生效通知"))
	FBCOperationResult NotifySkillRelease(FGuid CastId);
	/** 取消只清理当前施法，不补发生效；已经支付的动作消耗不倒放。 */
	UFUNCTION(BlueprintCallable, Category="角色|攻击", meta=(DisplayName="取消当前施法"))
	void CancelCast();
	/** 内容变更后立即验证技能和行动资格。 */
	void ValidateCurrentCast();
	/** 选择距离内且前方可见的敌对角色；自身技能返回自身。 */
	UFUNCTION(BlueprintPure, Category="角色|攻击", meta=(DisplayName="查找技能目标"))
	ABCCharacter* FindTarget(UBCSkillDefinition* Skill) const;
	/** 查询剩余冷却秒数。 */
	UFUNCTION(BlueprintPure, Category="角色|攻击", meta=(DisplayName="获取技能冷却"))
	float GetCooldownRemaining(UBCSkillDefinition* Skill) const;
	/** 查询施法标识，无效 GUID 表示空闲。 */
	UFUNCTION(BlueprintPure, Category="角色|攻击", meta=(DisplayName="获取当前施法标识"))
	FGuid GetCurrentCastId() const { return CurrentCastId; }
	/** 最近一次真实伤害结果。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category="角色|攻击", meta=(DisplayName="最近伤害结果"))
	FBCDamageResult LastDamage;
	/** 蓝图接收施法标识并播放动作，不能用观察事件重复扣血。 */
	UPROPERTY(BlueprintAssignable, Category="角色|攻击事件", meta=(DisplayName="技能施放开始"))
	FBCCastStarted OnCastStarted;
	/** 真正提交完成后的伤害通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|攻击事件", meta=(DisplayName="伤害已结算"))
	FBCDamageApplied OnDamageApplied;
	/** UI 使用的施法说明。 */
	FText Describe() const;
private:
	/** 校验距离、存活、阵营和遮挡。 */
	bool ValidateTarget(const UBCSkillDefinition* Skill, const ABCCharacter* Target) const;
	/** 所属角色。 */
	UPROPERTY(Transient)
	TObjectPtr<ABCCharacter> Character;
	/** 当前施放的共享定义。 */
	UPROPERTY(Transient)
	TObjectPtr<UBCSkillDefinition> CurrentSkill;
	/** 本次目标弱引用，销毁后自动失效。 */
	TWeakObjectPtr<ABCCharacter> CurrentTarget;
	/** 唯一施法身份，取消与生效后立即失效。 */
	FGuid CurrentCastId;
	/** 施法开始的会话时间。 */
	double CastStartedAt = 0.00;
	/** 游戏会话秒数。 */
	double ClockSeconds = 0.00;
	/** 每个技能标识的冷却截止时间。 */
	TMap<FName, double> Cooldowns;
};
