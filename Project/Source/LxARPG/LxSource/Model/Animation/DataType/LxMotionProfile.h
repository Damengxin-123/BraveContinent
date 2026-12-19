#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LxCharacterAnimationTypes.h"
#include "LxMotionProfile.generated.h"

class UAnimationAsset;
class ULxMotionSet;

/** 动作集覆盖来源。 */
UENUM(BlueprintType, meta=(DisplayName="动作集覆盖来源"))
enum class ELxMotionSource : uint8
{
	/** 角色。 */
	Character UMETA(DisplayName="角色"),
	/** 职业。 */
	Profession UMETA(DisplayName="职业"),
	/** 装备。 */
	Equipment UMETA(DisplayName="装备"),
	/** 技能。 */
	Skill UMETA(DisplayName="技能"),
	/** 临时。 */
	Temporary UMETA(DisplayName="临时")
};

/** 动作混合方式。 */
UENUM(BlueprintType, meta=(DisplayName="动作混合方式"))
enum class ELxMotionLayer : uint8
{
	/** 按动作预设。 */
	Automatic UMETA(DisplayName="按动作预设"),
	/** 上半身。 */
	UpperBody UMETA(DisplayName="上半身"),
	/** 全身。 */
	FullBody UMETA(DisplayName="全身"),
	/** 叠加姿态。 */
	Additive UMETA(DisplayName="叠加姿态")
};

/** 动画速率计算。 */
UENUM(BlueprintType, meta=(DisplayName="动画速率计算"))
enum class ELxMotionRateMode : uint8
{
	/** 按动作预设。 */
	Automatic UMETA(DisplayName="按动作预设"),
	/** 固定倍率。 */
	Fixed UMETA(DisplayName="固定倍率"),
	/** 按实际速度。 */
	Movement UMETA(DisplayName="按实际速度"),
	/** 按攻击速度。 */
	Attack UMETA(DisplayName="按攻击速度"),
	/** 按施法速度。 */
	Casting UMETA(DisplayName="按施法速度"),
	/** 按指定属性。 */
	Attribute UMETA(DisplayName="按指定属性"),
	/** 按指定时长。 */
	Duration UMETA(DisplayName="按指定时长"),
	/** 按动作进度。 */
	Progress UMETA(DisplayName="按动作进度")
};

/** 共享动作参数。 */
USTRUCT(BlueprintType, meta=(DisplayName="共享动作参数"))
struct LXARPG_API FLxMotionStyle
{
	GENERATED_BODY()
	/** 默认攻击使用上身，独占动作覆盖全身。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作参数", meta=(DisplayName="动作层"))
	ELxMotionLayer Layer = ELxMotionLayer::Automatic;
	/** 未指定时按步态、施法或攻击自动选取。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作参数", meta=(DisplayName="速率规则"))
	ELxMotionRateMode RateMode = ELxMotionRateMode::Automatic;
	/** 与动作和属性倍率相乘。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作参数", meta=(DisplayName="默认倍率", ClampMin="0.01", ClampMax="10.00"))
	float Rate = 1.00f;
	/** 按属性计算时的属性，缺少时使用原倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作参数", meta=(DisplayName="速率属性", Categories="属性", EditCondition="RateMode == ELxMotionRateMode::Attribute || RateMode == ELxMotionRateMode::Casting", EditConditionHides))
	FGameplayTag RateAttribute;
	/** 指定动作完整时长，单位秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作参数", meta=(DisplayName="完成时间（秒）", ClampMin="0.01", Units="s", EditCondition="RateMode == ELxMotionRateMode::Duration", EditConditionHides))
	float Duration = 1.00f;
	/** 实际速度除以原速，零表示使用动作集原速。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="参考原速（米每秒）", ClampMin="0.00", Units="m/s"))
	float ReferenceSpeed = 0.00f;
	/** 零表示采用默认下限，步态为零点零五，动作为零点二五。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="最小倍率", ClampMin="0.00"))
	float MinRate = 0.00f;
	/** 最终倍率上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="最大倍率", ClampMin="0.01", ClampMax="10.00"))
	float MaxRate = 3.00f;
	/** 前一个姿势向本动作过渡的时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="混入时间（秒）", ClampMin="0.00", Units="s"))
	float BlendIn = 0.10f;
	/** 本动作结束时的过渡时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="混出时间（秒）", ClampMin="0.00", Units="s"))
	float BlendOut = 0.15f;
	/** 控制该动作播放器的通知来源。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="接收动作通知"))
	bool bReceiveNotifies = true;
	/** 需要强制指定循环行为时启用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="覆盖默认循环"))
	bool bOverrideLoop = false;
	/** 只在覆盖默认循环时使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="循环播放", EditCondition="bOverrideLoop", EditConditionHides))
	bool bLoop = false;
	/** 使用动画自己提供的根运动，必须由全身动作和移动控制共同允许。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="使用动画根运动"))
	bool bUseRootMotion = false;
	/** 已满足公共规则后，还要求具备这些状态。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="附加所需状态"))
	FGameplayTagContainer Requires;
	/** 在默认安全规则之外增加排斥条件。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="附加排斥状态"))
	FGameplayTagContainer Excludes;
	/** 单独指定混合起始骨骼，留空按动作集或动画图分支。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="上身起始骨骼"))
	FName BranchBone;
	/** 叠加姿态最大权重。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="叠加权重", ClampMin="0.00", ClampMax="1.00"))
	float OverlayWeight = 1.00f;
	/** 全身动作是否禁用瞄准、转身和握持校正。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="动作参数", meta=(DisplayName="禁用附加姿态"))
	bool bDisablePoseCorrections = false;
};

/** 跨骨架复用的默认规则，一次配置即可供多个角色动作集引用。 */
UCLASS(BlueprintType, DisplayName="共享运动规则集")
class LXARPG_API ULxMotionRuleSet : public UDataAsset
{
	GENERATED_BODY()
public:
	/** 未列出的类型使用原生默认值。 */
	UPROPERTY(EditAnywhere, Category="共享运动规则", DisplayName="按动作覆盖公共规则")
	TMap<ELxCharacterMotionType, FLxMotionStyle> Styles;
	/** 基础运动与动作切换共用的最大历史姿势数。 */
	UPROPERTY(EditAnywhere, Category="共享运动规则", meta=(DisplayName="最大过渡层数", ClampMin="1", ClampMax="8"))
	int32 MaxDepth = 4;
};

/** 动作条件变体。 */
USTRUCT(BlueprintType, meta=(DisplayName="动作条件变体"))
struct LXARPG_API FLxMotionVariant
{
	GENERATED_BODY()
	/** 可用变体覆盖基础动作或为同一状态指定专属技能。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="运动状态", meta=(DisplayName="运动类型"))
	ELxCharacterMotionType Motion = ELxCharacterMotionType::Attack;
	/** 与动作集骨架匹配的序列、混合空间或蒙太奇。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="运动状态", meta=(DisplayName="动画资源"))
	TObjectPtr<UAnimationAsset> Animation;
	/** 有专用技能时优先于通用动作。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="技能标识"))
	FGameplayTag Skill;
	/** 同时具备时匹配。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="所需状态"))
	FGameplayTagContainer RequiredStates;
	/** 命中任意标签时跳过本变体。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="排斥状态"))
	FGameplayTagContainer ExcludedStates;
	/** 同类型中较大值优先，相同优先级使用配置顺序。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="选择优先级"))
	int32 Priority = 0;
	/** 只在该动作确实有特殊要求时启用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="单独设置动作参数"))
	bool bOverrideStyle = false;
	/** 覆盖该变体的速率和表现。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="动作参数", EditCondition="bOverrideStyle", EditConditionHides))
	FLxMotionStyle Style;
};

/** 按条件覆盖动作集。 */
USTRUCT(BlueprintType, meta=(DisplayName="按条件覆盖动作集"))
struct LXARPG_API FLxContextMotionSet
{
	GENERATED_BODY()
	/** 根据当前职业、装备或技能自动选择。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="运动状态", meta=(DisplayName="来源"))
	ELxMotionSource Source = ELxMotionSource::Equipment;
	/** 角色、职业、物品、技能或运动标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="运动状态", meta=(DisplayName="匹配标签"))
	FGameplayTag Match;
	/** 只读取该资产直接配置的动作，不递归展开其覆盖表。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="运动状态", meta=(DisplayName="动作集"))
	TObjectPtr<ULxMotionSet> Set;
	/** 同来源较高优先级先选。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="优先级"))
	int32 Priority = 0;
};

/** 活动动作覆盖。 */
USTRUCT(BlueprintType, meta=(DisplayName="活动动作覆盖"))
struct LXARPG_API FLxMotionOverride
{
	GENERATED_BODY()
	/** 覆盖身份，供拥有者准确撤销。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="编号"))
	FGuid Id;
	/** 同名来源重复提交时替换自身。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="来源名称"))
	FName Key;
	/** 来源决定层级。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="来源层级"))
	ELxMotionSource Source = ELxMotionSource::Temporary;
	/** 只在本角色可用，不能改写共享数据资产。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="动作集"))
	TObjectPtr<ULxMotionSet> Set;
	/** 同层优先级。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="优先级"))
	int32 Priority = 0;
};

/** 资源选择结果。仅在游戏线程使用，不跨线程保存角色或模块。 */
struct LXARPG_API FLxResolvedMotion
{
	/** 实际资源，可空以保留图内的原生播放器资源。 */
	UAnimationAsset* Asset = nullptr;
	/** 计算时采用的规则。 */
	FLxMotionStyle Style;
	/** 实际使用的资源来源，用于步幅换算。 */
	const ULxMotionSet* Source = nullptr;
	/** 已配置方向步态时使用其步幅。 */
	bool bDirectional = false;
	/** 由条件或专用表明确选择，优先于图内候选。 */
	bool bExplicit = false;
	/** 保留图内原有节点的类型和匹配规则。 */
	bool bFromGraph = false;
	/** 触发了公共排斥规则，必须阻止节点回退。 */
	bool bBlocked = false;
	/** 是否需要按动作集骨骼定义做局部混合。 */
	bool bUseLayer = false;
	/** 姿势历史上限。 */
	int32 MaxDepth = 4;
};

/** 运动动画播放指令。 */
USTRUCT(BlueprintType, meta=(DisplayName="运动动画播放指令"))
struct LXARPG_API FLxMotionPlayback
{
	GENERATED_BODY()
	/** 当前运动实例编号。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="实例编号"))
	FGuid StateId;
	/** 动作类型、施放编号、速率和循环意图。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="动画信号"))
	FLxCharacterAnimationSignal Signal;
	/** 通过骨骼校验后的资源。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="动画资源"))
	TObjectPtr<UAnimationAsset> Asset;
	/** 已经解析的分层、过渡和速率规则。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="播放参数"))
	FLxMotionStyle Style;
	/** 堆栈保存的最大过渡数量。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="最大过渡层数"))
	int32 MaxDepth = 4;
	/** 本次指令是否被规则阻止。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="是否排斥"))
	bool bBlocked = false;
	/** 采用动作集专属配置，优先于动作图静态资源。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="专用资源"))
	bool bExplicit = false;
	/** 来自角色动作图原始配置。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="使用图内配置"))
	bool bFromGraph = false;
	/** 根运动是否获移动控制模块许可。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="根运动生效"))
	bool bApplyRootMotion = false;
	/** 混合空间输入，默认横向为局部移动角度，纵向为速度。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="混合空间输入"))
	FVector BlendInput = FVector::ZeroVector;
	/** 实际播放时长，零表示无确定时长。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="实际时长（秒）"))
	float Duration = 0.00f;
	/** 动画片段时长，单位秒。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="原始时长（秒）"))
	float Length = 0.00f;
	/** 只在新实例播放的第一帧应用的资源起点（秒）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="播放起点（秒）"))
	float StartPosition = 0.00f;
	/** 指定的归一化位置，负值表示由播放器正常推进。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="指定进度"))
	float Position = -1.00f;
	/** 计入动画资源倍率后的时间推进速度。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="时间倍率"))
	float EffectiveRate = 1.00f;
	/** 是否将静态资源当成叠加动画处理。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="动作播放", meta=(DisplayName="叠加资源"))
	bool bAdditive = false;
};
