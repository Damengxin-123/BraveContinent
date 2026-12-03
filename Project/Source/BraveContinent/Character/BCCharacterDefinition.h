#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCCharacterDefinition.generated.h"

class USkeletalMesh;
class UAnimInstance;

/** 共享角色定义；每个角色的当前资源由属性组件独立持有。 */
UCLASS(BlueprintType, meta=(DisplayName="角色基础配置"))
class BRAVECONTINENT_API UBCCharacterDefinition : public UDataAsset
{
	GENERATED_BODY()
public:
	/** 初始显示名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="身份", meta=(DisplayName="角色名称"))
	FText CharacterName = FText::FromString(TEXT("冒险者"));
	/** 步行速度，米每秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="运动", meta=(DisplayName="步行速度", Units="m/s", ClampMin="0.10"))
	float WalkSpeed = 2.00f;
	/** 默认跑步速度，米每秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="运动", meta=(DisplayName="跑步速度", Units="m/s", ClampMin="0.10"))
	float RunSpeed = 4.00f;
	/** 按住冲刺后的速度，米每秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="运动", meta=(DisplayName="冲刺速度", Units="m/s", ClampMin="0.10"))
	float SprintSpeed = 7.00f;
	/** 跳跃初始竖直速度，米每秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="运动", meta=(DisplayName="跳跃速度", Units="m/s", ClampMin="0.10"))
	float JumpSpeed = 6.00f;
	/** 加速度，米每二次方秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="运动", meta=(DisplayName="移动加速度", Units="m/s^2", ClampMin="0.10"))
	float Acceleration = 20.00f;
	/** 制动减速度，米每二次方秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="运动", meta=(DisplayName="移动制动", Units="m/s^2", ClampMin="0.10"))
	float Braking = 20.00f;
	/** 默认跟随距离，米。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="镜头", meta=(DisplayName="镜头距离", Units="m", ClampMin="2.00", ClampMax="7.00"))
	float CameraDistance = 4.00f;
	/** 初始生命上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="属性", meta=(DisplayName="生命上限", ClampMin="1.00"))
	float MaxHealth = 100.00f;
	/** 初始法力上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="属性", meta=(DisplayName="法力上限", ClampMin="1.00"))
	float MaxMana = 80.00f;
	/** 初始体力上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="属性", meta=(DisplayName="体力上限", ClampMin="1.00"))
	float MaxStamina = 100.00f;
	/** 未冲刺时每秒恢复的体力。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="属性", meta=(DisplayName="体力每秒恢复", ClampMin="0.00"))
	float StaminaRecovery = 18.00f;
	/** 冲刺移动时每秒消耗的体力。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="属性", meta=(DisplayName="冲刺每秒消耗", ClampMin="0.00"))
	float SprintCost = 16.00f;
	/** 成功发起跳跃时消耗的体力。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="属性", meta=(DisplayName="跳跃体力消耗", ClampMin="0.00"))
	float JumpCost = 8.00f;
	/** 角色骨骼网格体，表现可独立替换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="表现", meta=(DisplayName="角色模型"))
	TSoftObjectPtr<USkeletalMesh> CharacterMesh;
	/** 运动动画蓝图；使用 CharacterMovement 的真实状态。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="表现", meta=(DisplayName="动画蓝图"))
	TSoftClassPtr<UAnimInstance> AnimationClass;
	/** 初始背包格数，不计已装备物品。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="内容", meta=(DisplayName="背包容量", ClampMin="1", ClampMax="200"))
	int32 BackpackCapacity = 20;
	/** 默认攻击力，供技能伤害计算使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="战斗", meta=(DisplayName="基础攻击力", ClampMin="0.00"))
	float AttackPower = 10.00f;
	/** 默认护甲。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="战斗", meta=(DisplayName="基础护甲", ClampMin="0.00"))
	float Armor = 0.00f;
	/** 初始护盾上限，默认没有护盾。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="战斗", meta=(DisplayName="护盾上限", ClampMin="0.00"))
	float MaxShield = 0.00f;
	/** 法力每秒恢复数值。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="属性", meta=(DisplayName="法力每秒恢复", ClampMin="0.00"))
	float ManaRecovery = 3.00f;
	/** 一直由角色基础来源维持的词条。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="内容", meta=(DisplayName="默认词条"))
	TArray<FBCGameplayEntry> DefaultEntries;
	/** 初始化时一次性给予的物品、技能和职业等数据。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="内容", meta=(DisplayName="初始内容效果"))
	TArray<FBCGameplayEntry> InitialEntries;
};
