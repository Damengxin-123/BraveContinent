#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LxCharacterFlightModule.generated.h"

class ULxCharacterLocomotionComponent;
class ALxBaseCharacter;

/** 飞行运动配置；对外采用米和秒，运行时量化为两位小数。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色飞行配置"))
struct LXARPG_API FLxCharacterFlightConfig
{
	GENERATED_BODY()
	/** 最大飞行速度，单位米每秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色|飞行", meta=(DisplayName="飞行速度", Units="m/s", ClampMin="0.01", Delta="0.01"))
	float Speed = 6.00f;
	/** 飞行加速度，单位米每平方秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色|飞行", meta=(DisplayName="飞行加速度（米/秒²）", ClampMin="0.01", Delta="0.01"))
	float Acceleration = 20.00f;
	/** 松开移动输入后的制动减速度，单位米每平方秒。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色|飞行", meta=(DisplayName="飞行制动减速度（米/秒²）", ClampMin="0.01", Delta="0.01"))
	float Braking = 12.00f;
	/** 检查参数是否有限且有效。 */
	bool IsValid() const;
	/** 返回已限制两位小数的配置。 */
	FLxCharacterFlightConfig Normalized() const;
};

/** 一次复制完整的飞行状态，避免开关和配置以不同次序到达。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色飞行同步状态"))
struct FLxCharacterFlightState
{
	GENERATED_BODY()
	/** 是否正在飞行。 */
	UPROPERTY(BlueprintReadOnly, meta=(DisplayName="正在飞行", Category="角色|飞行"))
	bool bActive = false;
	/** 本次飞行采用的运动配置。 */
	UPROPERTY(BlueprintReadOnly, meta=(DisplayName="飞行配置", Category="角色|飞行"))
	FLxCharacterFlightConfig Config;
};

/** 由角色运动组件持有的飞行模块，管理运动参数、来源和退出清理。 */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced, meta=(DisplayName="角色飞行模块"))
class LXARPG_API ULxCharacterFlightModule : public UObject
{
	GENERATED_BODY()
public:
	/** 绑定持有模块的角色运动组件。 */
	void InitializeModule(ULxCharacterLocomotionComponent* InOwner);
	/** 服务端开始飞行，同来源重复请求保持幂等，不抢占其他来源。 */
	bool StartFlight(const FLxCharacterFlightConfig& Config, UObject* Source);
	/** 停止指定来源的飞行，空来源表示强制清理。 */
	void StopFlight(UObject* Source = nullptr);
	/** 处理来源失效、死亡以及外部移动模式切换。 */
	void TickModule();
	/** 应用服务端或复制到达的状态并保存、恢复原运动参数。 */
	void ApplyState(const FLxCharacterFlightState& State);
	/** 查询当前飞行是否由指定对象拥有。 */
	bool IsOwnedBy(const UObject* Source) const;
	/** 结束角色生命周期时恢复参数并解除来源。 */
	void ShutdownModule();
private:
	/** 获取运动组件所属角色。 */
	ALxBaseCharacter* GetCharacter() const;
	/** 所属运动组件。 */
	UPROPERTY(Transient, BlueprintReadOnly, meta=(DisplayName="所属运动组件", Category="角色|飞行", AllowPrivateAccess="true"))
	TObjectPtr<ULxCharacterLocomotionComponent> OwnerComponent;
	/** 弱引用不会延长技能流程的生命周期。 */
	TWeakObjectPtr<UObject> FlightSource;
	/** 当前是否已经应用飞行参数。 */
	bool bApplied = false;
	/** 进入飞行前的引擎最大飞行速度，内部使用厘米每秒。 */
	float SavedFlySpeed = 0.00f;
	/** 进入飞行前的引擎加速度，内部使用厘米每平方秒。 */
	float SavedAcceleration = 0.00f;
	/** 进入飞行前的引擎飞行制动，内部使用厘米每平方秒。 */
	float SavedBraking = 0.00f;
};
