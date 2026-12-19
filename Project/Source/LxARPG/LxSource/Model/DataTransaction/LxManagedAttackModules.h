#pragma once
#include "CoreMinimal.h"
#include "LxCombatActionTypes.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxMarkerSkillUnitActor.h"
#include "LxManagedAttackModules.generated.h"

class ULxCharacterCombatManagementComponent;
class ULxCharacterMovementManagementComponent;
class ULxCharacterDataTransactionComponent;
class ULxSkillFlowNode;
class UStaticMeshComponent;
class AController;

/** 战斗业务对象共用所属组件、角色及世界访问。 */
UCLASS(Abstract)
class LXARPG_API ULxManagedAttackBase : public UObject
{
	GENERATED_BODY()
protected:
	/** 获取外层战斗组件。 */
	ULxCharacterCombatManagementComponent* Combat() const;
	/** 获取攻击者。 */
	AActor* Owner() const;
	/** 查询事务入口。 */
	ULxCharacterDataTransactionComponent* Data() const;
	/** 取得所在世界。 */
	virtual UWorld* GetWorld() const override;
};

/** 普攻按键和连击次序。 */
UCLASS(meta=(DisplayName="普通攻击与连击模块"))
class LXARPG_API ULxManagedBasicModule final : public ULxManagedAttackBase
{
	GENERATED_BODY()
	friend class ULxCharacterCombatManagementComponent;
	/** 开始一招或按住连击。 */
	bool Start(FGameplayTag Skill, bool bContinuous);
	/** 等待上一招结束后续击。 */
	void Continue();
	/** 停止连击，换武器时重置序号。 */
	void Stop(bool bReset);
	/** 按住状态。 */
	bool bHeld = false;
	/** 下一次是否出右拳。 */
	bool bRight = false;
	/** 按住期间的指定招式。 */
	FGameplayTag HeldSkill;
	/** 开始攻击时的控制者。 */
	TWeakObjectPtr<AController> Controller;
};

/** 只负责承接本次技能图的武器命中与结束出口。 */
UCLASS(meta=(DisplayName="武器命中转发单元"))
class LXARPG_API ALxManagedWeaponContact final : public ALxMarkerSkillUnitActor
{
	GENERATED_BODY()
	friend class ULxManagedMeleeModule;
	/** 接触来自战斗模块的武器扫掠，无需本标记额外收集碰撞体。 */
	virtual bool RequiresOverlapEventSources() const override { return false; }
	/** 在流程创建后连接当前攻击窗口。 */
	virtual void ActivateSkillUnit_Implementation() override;
	/** 转发真实扫掠结果。 */
	void Report(const FLxSkillUnitResult& Result);
};

/** 近身攻击命中窗口与命中筛选。 */
UCLASS(meta=(DisplayName="近身战斗模块"))
class LXARPG_API ULxManagedMeleeModule final : public ULxManagedAttackBase
{
	GENERATED_BODY()
	friend class ULxCharacterCombatManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxManagedBasicModule;
	friend class ULxManagedGuardModule;
	/** 当前请求与命中限制。 */
	UPROPERTY(Transient)
	FLxMeleeAttackRequest Request;
	/** 上一帧武器或手骨变换。 */
	FTransform Previous;
	/** 窗口关闭时刻，负值等结束通知。 */
	double EndTime = -1.00;
	/** 已处理目标。 */
	TSet<TWeakObjectPtr<AActor>> Seen;
	/** 已处理次数。 */
	int32 Count = 0;
	/** 扫掠防重入。 */
	bool bSweeping = false;
	/** 独立近身请求是否持有朝向控制。 */
	bool bFacing = false;
	/** 每个窗口仅触发一次连锁。 */
	bool bChain = false;
	/** 当前武器窗口节点。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxSkillFlowNode> Node;
	/** 对应的技能图转发单元。 */
	TWeakObjectPtr<ALxManagedWeaponContact> ContactUnit;
	/** 等待技能图接收的触碰。 */
	UPROPERTY(Transient)
	TArray<FLxSkillUnitResult> Pending;
	/** 打开指定近战请求。 */
	bool Start(const FLxMeleeAttackRequest& Input, FGuid CastId);
	/** 进入攻击有效期。 */
	void Open();
	/** 结束当前窗口并处理技能出口。 */
	void Close(bool bCompleted);
	/** 附加技能图单元。 */
	bool Attach(ALxManagedWeaponContact* Unit);
	/** 获取本次扫掠起点。 */
	FTransform Transform() const;
	/** 按运动轨迹分段扫掠。 */
	void Sweep();
	/** 命中后生成输出数据。 */
	void Hit(AActor* Target, const FHitResult& Impact, FVector Direction, bool bBlocked);
	/** 普通武器的伤害规则。 */
	void WeaponDamage(AActor* Target, const FLxSkillUnitResult& Result, float Damage);
	/** 手动技能组监听武器重叠。 */
	UFUNCTION()
	void Overlap(UPrimitiveComponent* Weapon, AActor* Other, UPrimitiveComponent* Part, int32 BodyIndex, bool bSweep, const FHitResult& HitResult);
};

/** 权威端格挡姿势与实际盾面判定。 */
UCLASS(meta=(DisplayName="格挡判定模块"))
class LXARPG_API ULxManagedGuardModule final : public ULxManagedAttackBase
{
	GENERATED_BODY()
	friend class ULxCharacterCombatManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
	/** 当前盾牌请求。 */
	UPROPERTY(Transient)
	FLxBlockRequest Request;
	/** 原碰撞模式。 */
	ECollisionEnabled::Type SavedCollision = ECollisionEnabled::NoCollision;
	/** 举盾。 */
	bool Start(const FLxBlockRequest& Input);
	/** 通知到达后开放判定。 */
	void Raise();
	/** 收盾或打断。 */
	bool Stop(bool bCancel);
	/** 恢复盾面与动作。 */
	void Reset();
	/** 验证朝向与实际盾面。 */
	bool CanBlock(const UPrimitiveComponent* Hit, FVector Direction) const;
	/** 发布格挡结果。 */
	bool Confirm(const FLxBlockHitResult& Hit);
};

/** 拉弦、魔力箭、实体箭与三发弩。 */
UCLASS(meta=(DisplayName="远程战斗模块"))
class LXARPG_API ULxManagedRangedModule final : public ULxManagedAttackBase
{
	GENERATED_BODY()
	friend class ULxCharacterCombatManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FLxIndependentAttacksTest;
#endif
	/** 持有弓。 */
	bool HasBow() const;
	/** 持有机关弩。 */
	bool HasCrossbow() const;
	/** 箭袋加速。 */
	bool Swift() const;
	/** 拉弦比例。 */
	float DrawRatio() const;
	/** 当前弹药。 */
	FGameplayTag Ammo() const;
	/** 射击请求。 */
	bool Input(bool bDown, bool bMagic, FVector Direction);
	/** 发射一次。 */
	bool Shoot(float Power, bool bMagic, FVector Direction);
	/** 开始三连发。 */
	bool Burst(FVector Direction);
	/** 推进弩射击。 */
	void Fire();
	/** 完成装填。 */
	void Reload();
	/** 停止射击。 */
	void Stop(bool bReset);
	/** 三连发计时。 */
	FTimerHandle BurstTimer;
	/** 装填计时。 */
	FTimerHandle ReloadTimer;
	/** 按下时的控制者。 */
	TWeakObjectPtr<AController> Controller;
	/** 弩按下等待松开。 */
	bool bPending = false;
	/** 连发方向。 */
	FVector Aim;
};

/** 运动组件持有的战斗表现模块，负责动作与弓弦，位移由移动控制负责。 */
UCLASS()
class LXARPG_API ULxManagedCombatMotion final : public UObject
{
	GENERATED_BODY()
	friend class ULxCharacterMovementManagementComponent;
	friend class ULxCharacterCombatManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
	/** 在运动层执行自定义动作蒙太奇及拉弓表现。 */
	void Present(const FLxCombatActionSnapshot& State);
	/** 计算持弓角色当前的拉弦点。 */
	bool BowNock(FVector& Position) const;
	/** 更新拉弦、箭身及两段弓弦。 */
	void DrawBow();
	/** 回收本角色临时表现。 */
	void Shutdown();
	/** 动作期间持有的蒙太奇。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> Playing;
	/** 临时箭身。 */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ArrowMesh;
	/** 上下两段弓弦。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Strings;
	/** 当前角色的弓模型。 */
	TWeakObjectPtr<UStaticMeshComponent> Bow;
	/** 箭矢搭弦起点。 */
	FVector RestMeters = FVector::ZeroVector;
	/** 弓弦固定点之间的插值比例。 */
	float NockRatio = 0.50f;
};
