#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillEnum.h"
#include "LxCombatActionTypes.h"
#include "LxCharacterCombatManagementComponent.generated.h"

class ULxEquipment;
class ULxEquipmentVisualDefinition;
class ULxManagedCombatMotion;
class UBoxComponent;
struct FLxDamageReceiveResult;
class ULxManagedBasicModule;
class ULxManagedMeleeModule;
class ULxManagedRangedModule;
class ULxManagedGuardModule;

class ULxManagedSkillCastModule;
class ULxCombatOutputModule;
class ULxCharacterDataTransactionComponent;
struct FLxSkillCastContext;

/** 管理本角色的施法会话和输出。动作由运动层执行，目标自行结算承伤。 */
UCLASS(ClassGroup=(Custom), HideCategories=(Activation, Collision, Cooking, Tags, ComponentTick, ComponentReplication, AssetUserData), meta=(DisplayName="角色战斗管理组件"))
class LXARPG_API ULxCharacterCombatManagementComponent : public ULxCharacterComponentBase
{
	GENERATED_BODY()

public:
	/** 创建角色独有的施法与输出业务对象。 */
	ULxCharacterCombatManagementComponent();

	/** 作为可独立查询的战斗功能注册。 */
	virtual ELxCharacterFeature GetCharacterFeature() const override final { return ELxCharacterFeature::CombatManagement; }

	/** 连接角色生命周期与施法会话。 */
	virtual void BaseComponentInitialize() override;

	/** 仅复制施法状态，命中计算留在权威端。 */
	virtual void ReadyForReplication() override;

protected:
	/** 进入游戏时按需初始化。 */
	virtual void BeginPlay() override;
	/** 角色离场时取消未完成的动作。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 注销前撤销持续技能及监听。 */
	virtual void OnUnregister() override;

	/** 只在连续攻击和接触窗口期间更新。 */
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	/** 同步战斗动作和远程武器状态。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FLxCharacterTestAccess;
#endif
	/** 休息期间禁止新攻击和施法。 */
	bool bResting = false;
	/** 检查当前动作和生命状态。 */
	bool CanRest() const;
	/** 装备外观和换装协调。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxManagedAppearanceModule> Appearance;
	/** 引导回城的延迟执行句柄。 */
	FTimerHandle TownRecallTimer;
	/** 回城目的地。 */
	TWeakObjectPtr<AActor> TownRecallDestination;
	/** 校验存活后完成传送。 */
	void FinishTownRecall();
	friend class ALxPlayerCharacter;
	/** 玩家瞄准模块，由角色绑定输入源。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxPlayerAimModule> AimModule;
	friend class ULxManagedBasicModule;
	friend class ULxManagedMeleeModule;
	friend class ULxManagedRangedModule;
	friend class ULxManagedGuardModule;
	friend class ULxManagedAttackBase;
	friend class ULxManagedCombatMotion;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FLxIndependentAttacksTest;
#endif
	/** 普通攻击与连击模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedBasicModule> Basic;
	/** 近身战斗模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedMeleeModule> Melee;
	/** 远程战斗模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedRangedModule> Ranged;
	/** 格挡判定模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedGuardModule> Guard;
	/** 战斗动作状态。 */
	UPROPERTY(ReplicatedUsing=OnRep_Action)
	FLxCombatActionSnapshot State;
	/** 当前主手。 */
	TWeakObjectPtr<ULxEquipment> Main;
	/** 当前副手。 */
	TWeakObjectPtr<ULxEquipment> Off;
	/** 主手判定配置。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxEquipmentVisualDefinition> MainDef;
	/** 副手判定配置。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxEquipmentVisualDefinition> OffDef;
	/** 独立武器判定体。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> WeaponBox;
	/** 独立盾面判定体。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> ShieldBox;
	/** 本次动作开始的游戏时间。 */
	double Started = 0.00;
	/** 结束通知期间避免重入。 */
	bool bEnding = false;
	/** 监听新装备栏。 */
	UFUNCTION()
	void RefreshHands();
	/** 有效受击时请求受击动作。 */
	UFUNCTION()
	void HandleHurt(const FLxDamageReceiveResult& Result, AActor* Attacker);
	/** 当前是否配有盾牌。 */
	bool HasShield() const;
	/** 当前是否持有近战武器。 */
	bool IsMeleeWeapon() const;
	/** 获取近身战斗状态。 */
	ELxCloseCombatState CloseState() const;
	/** 广播动作状态。 */
	UFUNCTION()
	void OnRep_Action();
	/** 按需启用更新并发布快照。 */
	void Publish();
	/** 提交权威战斗命令。 */
	bool Command(ELxCombatCommand Input, FGameplayTag Skill, FVector Direction);
	/** 接收客户端战斗输入。 */
	UFUNCTION(Server, Reliable)
	void ServerCombatCommand(ELxCombatCommand Input, FGameplayTag Skill, FVector_NetQuantizeNormal Direction);
	/** 检查是否可以独占身体动作。 */
	bool CanAct() const;
	/** 请求运动层接管动作。 */
	bool StartBody(ELxCombatAction Action, ELxCharacterMotionType Type, FGameplayTag Tag = {}, UAnimMontage* Montage = nullptr);
	/** 完成动作并释放其占用。 */
	void FinishBody(bool bCancel);
	/** 清理战斗状态。 */
	void Interrupt();
	/** 按编号接收动作通知。 */
	void ActionEvent(const FLxCharacterAnimationEvent& Event);
	/** 武器窗口提前收尾。 */
	void CloseStrike(FGuid Id, bool bCompleted);
	/** 启动当前技能的武器命中窗口。 */
	void OpenStrike(class ULxSkill* Skill);
	/** 请求运动组件执行位移。 */
	bool Evade(FVector Direction, FVector Facing, float Seconds, float Meters, bool bSide, bool bRecovery);
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxManagedSkillCastModule;

	/** 本角色技能释放模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedSkillCastModule> Casting;
	/** 本角色伤害输出模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxCombatOutputModule> Output;
	/** 处理输入时只通过本角色事务入口查询数据。 */
	ULxCharacterDataTransactionComponent* GetTransaction() const;
	/** 记录当前申请的角色动作，防止取消旧技能误停新动作。 */
	FGuid MotionId;
	/** 记录是否已完成事件绑定。 */
	bool bInitialized = false;
	/** 判断施法时的存活和动作占用条件。 */
	bool CanStartSkillCast() const;
	/** 按角色已拥有的技能和符文编号解释输入。 */
	bool Submit(FGameplayTag Id, ELxSkillReleaseInputState Input, const FLxSkillCastContext& Context, FGuid Rune);
	/** 申请运动层播放技能动作。 */
	bool RequestSkillMotion(FGuid Id, FGameplayTag Skill, ELxCharacterMotionType Motion);
	/** 请求运动层保持或释放姿势。 */
	void RequestSetSkillActionPoseHeld(bool bHeld);
	/** 请求运动层结束本次动作。 */
	void RequestStopSkillActionAnimation();
	/** 死亡时结束当前施法和后台技能。 */
	UFUNCTION()
	void HandleLife(bool bAlive, FGameplayTag StateTag);
	/** 解除所有施法监听，重复调用安全。 */
	void ShutdownCombat();

	/** 服务端校验并执行技能释放输入。 */
	UFUNCTION(Server, Reliable, Category="角色|战斗|网络", DisplayName="服务端处理技能释放输入")
	void ServerHandleSkillItemReleaseInput(FGameplayTag InSkillItemIDTag, ELxSkillReleaseInputState InInputState,
		AActor* InTargetActor, FVector_NetQuantize InAimLocation, bool bInHasAimLocation,
		FVector_NetQuantizeNormal InAimDirection, bool bInHasAimDirection, FGuid InRuneSkillId);

	/** 拥有该角色的客户端限频上报按住施法瞄准；释放点由服务端角色锚点重新计算。 */
	UFUNCTION(Server, Unreliable, Category="角色|战斗|网络", DisplayName="服务端更新按住施法瞄准")
	void ServerUpdateHeldSkillAim(FGameplayTag InSkillItemIDTag, AActor* InTargetActor,
		FVector_NetQuantize InAimLocation, FVector_NetQuantizeNormal InAimDirection);
};
