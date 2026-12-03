#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Character/BCCharacterTypes.h"
#include "BCCharacter.generated.h"

class UBCAttributeSet;
class UBCCharacterContentComponent;
class UBCCharacterEffectComponent;
class UBCCharacterAttackComponent;
class UBCCharacterInteractionComponent;
class UBCLocomotionComponent;
class UBCCharacterDefinition;
class USpringArmComponent;
class UCameraComponent;

/** 角色组合根；整合运动和资源，将真实状态汇总为展示快照。 */
UCLASS(Blueprintable, hidecategories=(Replication, Networking, Input, HLOD, Cooking), meta=(DisplayName="基础冒险角色"))
class BRAVECONTINENT_API ABCCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	/** 创建独立业务组件、跟随镜头与胶囊体。 */
	ABCCharacter();
	/** 初始化配置，再按依赖顺序初始化属性和运动。 */
	virtual void BeginPlay() override;
	/** 低频发布界面快照，处理测试场地坠落回位。 */
	virtual void Tick(float DeltaSeconds) override;
	/** 结束输入并清除快照订阅。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 按固定依赖顺序初始化五类组件，可供派生单位在生成前配置。 */
	void InitializeMechanics(UBCCharacterDefinition* InDefinition);
	/** 获取唯一内容数据源。 */
	UFUNCTION(BlueprintPure, Category="角色|模块", meta=(DisplayName="获取角色内容组件"))
	UBCCharacterContentComponent* GetContent() const { return Content; }
	/** 获取统一效果事务入口。 */
	UFUNCTION(BlueprintPure, Category="角色|模块", meta=(DisplayName="获取角色效果组件"))
	UBCCharacterEffectComponent* GetEffects() const { return Effects; }
	/** 获取角色攻击组件。 */
	UFUNCTION(BlueprintPure, Category="角色|模块", meta=(DisplayName="获取角色攻击组件"))
	UBCCharacterAttackComponent* GetAttack() const { return Attack; }
	/** 获取角色交互组件。 */
	UFUNCTION(BlueprintPure, Category="角色|模块", meta=(DisplayName="获取角色交互组件"))
	UBCCharacterInteractionComponent* GetInteraction() const { return Interaction; }
	/** 简单阵营关系，负一为中立；后续可替换为阵营关系表。 */
	UFUNCTION(BlueprintPure, Category="角色|阵营", meta=(DisplayName="是否敌对单位"))
	bool IsHostileTo(const ABCCharacter* Other) const;
	/** 玩家默认零，怪物默认一，中立单位使用负一。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色|阵营", meta=(DisplayName="阵营编号"))
	int32 TeamId = 0;
	/** 返回运动请求入口。 */
	UFUNCTION(BlueprintPure, Category="角色|模块", meta=(DisplayName="获取运动组件"))
	UBCLocomotionComponent* GetLocomotion() const { return Locomotion; }
	/** 返回唯一属性数据源。 */
	UFUNCTION(BlueprintPure, Category="角色|模块", meta=(DisplayName="获取属性组件"))
	UBCAttributeSet* GetAttributes() const;
	/** 即时查询完整状态，避免首次订阅等待下一次事件。 */
	UFUNCTION(BlueprintPure, Category="角色|数据", meta=(DisplayName="获取角色快照"))
	FBCCharacterSnapshot GetSnapshot() const;
	/** 按滚轮方向调整镜头，距离在内部统一换算为米。 */
	UFUNCTION(BlueprintCallable, Category="角色|镜头", meta=(DisplayName="缩放跟随镜头"))
	void ZoomCamera(float Steps);
	/** 测试场地回到出生点并恢复资源。 */
	UFUNCTION(BlueprintCallable, Category="角色|测试场地", meta=(DisplayName="返回出生点"))
	void ReturnToStart();
	/** C++ 快照通知；订阅者需要在换角色时解绑句柄。 */
	FBCSnapshotChanged OnSnapshotChanged;
protected:
	/** 可替换的共享角色定义。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|配置", meta=(DisplayName="基础配置"))
	TSoftObjectPtr<UBCCharacterDefinition> DefinitionAsset;
	/** 背包、装备、属性、增益、技能和职业的统一所有者。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|模块", meta=(DisplayName="角色内容组件"))
	TObjectPtr<UBCCharacterContentComponent> Content;
	/** 支持词条、效果包及来源撤销的事务入口。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|模块", meta=(DisplayName="角色效果组件"))
	TObjectPtr<UBCCharacterEffectComponent> Effects;
	/** 技能施放和伤害结算。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|模块", meta=(DisplayName="角色攻击组件"))
	TObjectPtr<UBCCharacterAttackComponent> Attack;
	/** 交互候选与会话。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|模块", meta=(DisplayName="角色交互组件"))
	TObjectPtr<UBCCharacterInteractionComponent> Interaction;
	/** 共用运动执行层。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|模块", meta=(DisplayName="运动组件"))
	TObjectPtr<UBCLocomotionComponent> Locomotion;
	/** 遇墙自动收缩的镜头摇臂。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|镜头", meta=(DisplayName="镜头摇臂"))
	TObjectPtr<USpringArmComponent> CameraBoom;
	/** 第三人称跟随镜头。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|镜头", meta=(DisplayName="跟随镜头"))
	TObjectPtr<UCameraComponent> FollowCamera;
private:
	/** 内容变化时立即同步死亡和行动限制，不在 UI 中修改业务。 */
	void HandleContentChanged();
	/** 初始化是否已经完成。 */
	bool bMechanicsInitialized = false;
	/** 上次生命状态，用于复活后恢复运动模式。 */
	bool bWasDead = false;
	/** 当前内容变化订阅句柄。 */
	FDelegateHandle ContentChangedHandle;
	/** 当前加载的定义，确保软加载完成后保持生命周期。 */
	UPROPERTY(Transient)
	TObjectPtr<UBCCharacterDefinition> RuntimeDefinition;
	/** 本次进入场地的出生位置。 */
	FTransform StartTransform;
	/** 快照发布的累计秒数。 */
	float SnapshotElapsed = 0.00f;
};
