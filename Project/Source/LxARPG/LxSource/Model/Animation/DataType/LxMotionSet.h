#pragma once

#include "LxMotionProfile.h"
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LxCharacterAnimationTypes.h"
#include "LxMotionSet.generated.h"

class USkeleton;
class ULxAnimInstanceBase;
class UAnimSequence;

/** 同一骨架共享的动画资产。常用动作只填类型和动画，条件变体与参数均可省略。 */
UCLASS(BlueprintType, DisplayName="角色动作集")
class LXARPG_API ULxMotionSet : public UDataAsset
{
	GENERATED_BODY()
public:
	/** 适用骨骼。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|骨骼", meta=(DisplayName="适用骨骼"))
	TObjectPtr<USkeleton> Skeleton;
	/** 共享动作图。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|骨骼", meta=(DisplayName="共享动作图"))
	TSubclassOf<ULxAnimInstanceBase> SharedGraph;
	/** 简单配置入口，只需选择状态及资源。未填写的动作继续使用下方已有步态和全身动作。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|常用", meta=(DisplayName="运动类型与动画", AllowedClasses="/Script/Engine.AnimSequence,/Script/Engine.AnimComposite,/Script/Engine.AnimMontage,/Script/Engine.BlendSpace"))
	TMap<ELxCharacterMotionType, TObjectPtr<UAnimationAsset>> Animations;
	/** 可选的共享参数资产，空值直接采用系统内置规则。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|常用", DisplayName="共享规则（可选）")
	TObjectPtr<ULxMotionRuleSet> Rules;
	/** 为少数武器或状态设置不同动画。未命中时退回通用配置。 */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="角色动作集|例外", meta=(DisplayName="条件动作", TitleProperty="Motion"))
	TArray<FLxMotionVariant> Variants;
	/** 自动按角色身份、职业、装备或技能匹配，按需引用其他动作集。 */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="角色动作集|例外", meta=(DisplayName="动作覆盖", TitleProperty="Match"))
	TArray<FLxContextMotionSet> Overrides;
	/** 普通人形默认使用共享动作图中的分层起点。 */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="角色动作集|骨骼", DisplayName="上身分层骨骼（可选）")
	FName UpperBodyBone;
	/** 可选的单独动作过渡深度，零使用共享规则。 */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="角色动作集|例外", meta=(DisplayName="过渡层数覆盖", ClampMin="0", ClampMax="8"))
	int32 OverrideDepth = 0;
	/** 步行序列。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="步行序列"))
	TObjectPtr<UAnimSequence> Walk;
	/** 步行原速（米/秒）。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="步行原速（米/秒）"))
	float WalkMetersPerSecond = 1.65f;
	/** 奔跑序列。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="奔跑序列"))
	TObjectPtr<UAnimSequence> Jog;
	/** 奔跑原速（米/秒）。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="奔跑原速（米/秒）"))
	float JogMetersPerSecond = 3.75f;
	/** 冲刺序列。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="冲刺序列"))
	TObjectPtr<UAnimSequence> Sprint;
	/** 冲刺原速（米/秒）。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="冲刺原速（米/秒）"))
	float SprintMetersPerSecond = 7.00f;
	/** 左转踏步。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|转身", meta=(DisplayName="左转踏步"))
	TObjectPtr<UAnimSequence> LeftTurn;
	/** 右转踏步。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|转身", meta=(DisplayName="右转踏步"))
	TObjectPtr<UAnimSequence> RightTurn;
	/** 朝向固定时按实际移动方向选择步态。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="后退步行"))
	TObjectPtr<UAnimSequence> BackWalk;
	/** 向角色左方移动的步态。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="左侧移"))
	TObjectPtr<UAnimSequence> StrafeLeft;
	/** 向角色右方移动的步态。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="右侧移"))
	TObjectPtr<UAnimSequence> StrafeRight;
	/** 战斗架势下主手近战武器和副手盾牌同时装备时的待机。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|步态", meta=(DisplayName="剑盾待机"))
	TObjectPtr<UAnimSequence> ShieldIdle;
	/** 徒手战斗用首帧作为上半身架势，留空时取左拳动画的起势。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|战斗架势", meta=(DisplayName="徒手举拳姿势"))
	TObjectPtr<UAnimSequence> UnarmedGuard;
	/** 通过独立动作通道播放的徒手、闪避、受击和倒地序列。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|动作", meta=(DisplayName="全身动作"))
	TMap<ELxCharacterMotionType, TObjectPtr<UAnimSequence>> BodyActions;
	/** 仰俯骨骼（从腰到胸）。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|瞄准", meta=(DisplayName="仰俯骨骼（从腰到胸）"))
	TArray<FName> SpineBones;
	/** 骨盆骨骼。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|物理", meta=(DisplayName="骨盆骨骼"))
	FName PelvisBone = TEXT("pelvis");
	/** 启用死亡布娃娃。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|物理", meta=(DisplayName="启用死亡布娃娃"))
	bool bDeathPhysics = true;
	/** 致命冲击速度（米/秒）。 */
	UPROPERTY(EditAnywhere, Category="角色动作集|物理", meta=(DisplayName="致命冲击速度（米/秒）"))
	float ImpactSpeed = 3.00f;
};
