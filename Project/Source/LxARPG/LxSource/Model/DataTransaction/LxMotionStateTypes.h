#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxMotionStateTypes.generated.h"

/** 运动互斥组。 */
UENUM(BlueprintType, meta=(DisplayName="运动互斥组"))
enum class ELxMotionChannel : uint8
{
	/** 基础运动。 */
	Base UMETA(DisplayName="基础运动"),
	/** 动作。 */
	Action UMETA(DisplayName="动作"),
	/** 全身独占。 */
	Exclusive UMETA(DisplayName="全身独占"),
	/** 姿态。 */
	Posture UMETA(DisplayName="姿态")
};

/** 运动阶段。 */
UENUM(BlueprintType, meta=(DisplayName="运动阶段"))
enum class ELxMotionPhase : uint8
{
	/** 开始。 */
	Starting UMETA(DisplayName="开始"),
	/** 执行中。 */
	Active UMETA(DisplayName="执行中"),
	/** 姿势保持。 */
	Held UMETA(DisplayName="姿势保持"),
	/** 结束中。 */
	Ending UMETA(DisplayName="结束中")
};

/** 运动状态请求。 */
USTRUCT(BlueprintType, meta=(DisplayName="运动状态请求"))
struct LXARPG_API FLxMotionStateRequest
{
	GENERATED_BODY()
	/** 只描述表现，不授予伤害、无敌或移动权限。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="运动状态", meta=(DisplayName="运动类型"))
	ELxCharacterMotionType Motion = ELxCharacterMotionType::None;
	/** 同一来源可以成批结束，空名称只允许按编号结束。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="运动状态", meta=(DisplayName="来源"))
	FName Source;
	/** 零表示由调用方结束。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="持续时间（秒）", ClampMin="0", Units="s"))
	float Duration = 0.00f;
	/** 用于动作匹配的技能标识，真实技能释放仍从战斗事务提交。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="技能标识"))
	FGameplayTag Skill;
	/** 负数使用公共优先级，业务表现不能覆盖死亡。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="优先级覆盖", ClampMin="-1", ClampMax="99"))
	int32 Priority = -1;
	/** 允许更高优先级的普通请求打断。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="允许打断"))
	bool bInterruptible = true;
	/** 外部提供的表现速率倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="动作倍率", ClampMin="0.01"))
	float Rate = 1.00f;
	/** 附加状态标识可选择通用动作的不同变体。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="运动状态", meta=(DisplayName="动作变体"))
	FGameplayTag Variant;
};

/** 角色运动状态实例。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色运动状态实例"))
struct LXARPG_API FLxMotionState
{
	GENERATED_BODY()
	/** 实例身份，动作通道优先使用本次施放编号。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="实例编号"))
	FGuid Id;
	/** 基础运动、动作、姿态及独占表现的分组。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="互斥组"))
	ELxMotionChannel Channel = ELxMotionChannel::Base;
	/** 本次运动的默认状态标签。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="状态标签"))
	FGameplayTag Tag;
	/** 可选的自定义标签。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="动作变体"))
	FGameplayTag Variant;
	/** 状态来源。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="来源"))
	FName Source;
	/** 当前阶段，姿势保持不会清除本次动作。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="阶段"))
	ELxMotionPhase Phase = ELxMotionPhase::Active;
	/** 实际运动类型、速度、方向和技能标识。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="运动信号"))
	FLxCharacterMotionSignal Signal;
	/** 状态激活的服务器世界时间。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="开始时间（秒）"))
	float StartSeconds = 0.00f;
	/** 零表示无显式期限。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="持续时间（秒）"))
	float Duration = 0.00f;
	/** 分组内优先级。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="优先级"))
	int32 Priority = 0;
	/** 能否被普通动作替代。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", meta=(DisplayName="允许打断"))
	bool bInterruptible = true;
	/** 显式表现倍率调整，不改写源信号。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", DisplayName="手动速率倍率")
	float RateScale = 1.00f;
	/** 外部驱动的归一化进度，负数表示自动推进。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="运动状态", DisplayName="手动进度")
	float Position = -1.00f;
	/** 被独占动作覆盖时继续记录基础运动事实。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, NotReplicated, Category="运动状态", meta=(DisplayName="暂时被覆盖"))
	bool bSuppressed = false;
};

/** 所有种族复用的运动状态语义，数据资产只声明例外。 */
namespace LxMotionRules
{
	/** 查询枚举对应的原生标签。 */
	LXARPG_API FGameplayTag Tag(ELxCharacterMotionType Motion);
	/** 基础和动作互不排斥，全身独占动作压制下层姿态。 */
	LXARPG_API ELxMotionChannel Channel(ELxCharacterMotionType Motion);
	/** 查询默认动作优先级。 */
	LXARPG_API int32 Priority(ELxCharacterMotionType Motion);
	/** 循环步态和持续姿态的默认策略。 */
	LXARPG_API bool Loops(ELxCharacterMotionType Motion);
	/** 按服务器同步时钟读取时间，无游戏状态时使用本地世界时间。 */
	LXARPG_API double Seconds(const UWorld* World);
}
