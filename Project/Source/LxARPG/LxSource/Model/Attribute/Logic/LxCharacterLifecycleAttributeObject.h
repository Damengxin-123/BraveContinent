#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxCharacterSpecialAttributeObject.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxDeathImpact.h"
#include "LxCharacterLifecycleAttributeObject.generated.h"

/** 角色生命周期特殊属性业务对象，负责死亡与复活时的移动控制。 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced, DisplayName="角色生命周期特殊属性")
class LXARPG_API ULxCharacterLifecycleAttributeObject : public ULxCharacterSpecialAttributeObject
{
	GENERATED_BODY()

public:
	/** 绑定角色属性变化事件并检查初始生命值。 */
	virtual void InitializeSpecialAttributeObject(ULxCharacterAttributeComponent* InOwnerComponent) override;

	/** 解除角色属性变化事件。 */
	virtual void DeinitializeSpecialAttributeObject() override;

	/** 根据当前存活状态应用移动控制、倒地动画和延迟销毁逻辑。 */
	void ApplyLifecycleState(bool bInAlive);

	/** 在生命扣除触发死亡广播之前记录这次致命命中。 */
	void RecordFatalImpact(const FLxDeathImpact& Impact) { DeathImpact = Impact; }

	/** 存档和菜单预览使用接管物理前的网格变换。 */
	FTransform GetPresentationTransform(const FTransform& Current) const { return bRagdollActive ? MeshRelative : Current; }

	/** 判断角色当前是否存活。 */
	bool IsCharacterAlive() const { return bIsAlive; }

	/** 设置角色当前存活状态，并通知统一属性组件。 */
	void SetCharacterAliveState(bool bInAlive);

	/** 设置生命值归零后是否等待AI行为树明确进入死亡。 */
	void SetDeferDeathForAI(bool bInDefer) { bDeferDeathForAI = bInDefer; }

	/** 注册存活状态网络复制字段。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 获取存活状态标签。 */
	FGameplayTag GetAliveStateTag() const { return AliveStateTag; }

	/** 获取死亡状态标签。 */
	FGameplayTag GetDeadStateTag() const { return DeadStateTag; }

protected:
	/** 死亡时是否禁用角色移动。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡时禁用移动")
	bool bDisableMovementWhenDead = true;

	/** 角色死亡后是否自动销毁角色对象。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡后销毁角色")
	bool bDestroyCharacterWhenDead = true;

	/** 角色死亡后等待多少秒销毁角色对象。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡后销毁延迟", meta=(ClampMin="0.0", UIMin="0.0", Units="s"))
	float DeathDestroyDelay = 2.0f;

	/** 角色进入死亡状态时发送给动画系统的倒地动画类型。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="倒地动画类型")
	ELxCharacterMotionType DeathAnimationType = ELxCharacterMotionType::Dead;

	/** 存活状态标签。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="存活状态标签", meta=(Categories="角色状态.生命周期状态"))
	FGameplayTag AliveStateTag;

	/** 死亡状态标签。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡状态标签", meta=(Categories="角色状态.生命周期状态"))
	FGameplayTag DeadStateTag;

private:
	/** 死亡上下文与存活位同属一个复制对象。 */
	UPROPERTY(Replicated) FLxDeathImpact DeathImpact;
	/** 复制本次死亡是否应使用怪物尸体，兼容客户端尚无刷怪点引用。 */
	UPROPERTY(Replicated)
	bool bMonsterCorpse = false;
	/** 按角色动作集接管或还原网格和胶囊碰撞。 */
	void SetDeathPhysics(bool bEnable);
	/** 是否已经完成本次物理接管。 */
	bool bRagdollActive = false;
	/** 复活时恢复的网格相对变换。 */
	FTransform MeshRelative;
	/** 复活时恢复的原始挂接父组件。 */
	TWeakObjectPtr<USceneComponent> MeshParent;
	/** 原网格挂点。 */
	FName MeshSocket;
	/** 原网格碰撞预设。 */
	FName MeshProfile;
	/** 原网格碰撞开关。 */
	ECollisionEnabled::Type MeshCollision = ECollisionEnabled::NoCollision;
	/** 原胶囊碰撞开关。 */
	ECollisionEnabled::Type CapsuleCollision = ECollisionEnabled::QueryAndPhysics;
	/** 保存角色原网格自定义通道响应。 */
	FCollisionResponseContainer MeshResponses;
	/** 保存网格原碰撞对象类型。 */
	ECollisionChannel MeshObjectType = ECC_Pawn;

	/** 存活状态复制回调。 */
	UFUNCTION(Category="角色|属性|生命周期|网络", DisplayName="同步角色存活状态")
	void OnRep_IsAlive();

	/** 角色属性变化时检查生命值是否已经归零。 */
	UFUNCTION(Category="角色|特殊属性|生命周期", DisplayName="处理生命周期属性变化")
	void HandleCharacterAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot);

	/** 在权威端根据指定属性快照检查并触发死亡。 */
	void EvaluateDeathFromAttributeSnapshot(const FLxTypedAttributeSnapshot& AttributeSnapshot) const;

	/** 根据当前运行时属性检查并触发死亡。 */
	void EvaluateDeathFromCurrentAttributes() const;

	/** 对死亡角色播放倒地动画，并由权威端启动销毁倒计时。 */
	void StartDeathSequence();

	/** 当前死亡表现和销毁倒计时是否已经启动。 */
	bool bDeathSequenceStarted = false;
	/** AI角色等待行为树执行进入死亡时保持存活状态。 */
	bool bDeferDeathForAI = false;

	/** 当前角色是否存活。 */
	UPROPERTY(VisibleAnywhere, ReplicatedUsing=OnRep_IsAlive, Category="角色|属性|生命周期", DisplayName="角色是否存活")
	bool bIsAlive = true;

public:
	/** 创建生命周期特殊属性并设置默认状态标签。 */
	ULxCharacterLifecycleAttributeObject();
};
