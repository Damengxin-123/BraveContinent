#pragma once

#include "Containers/Queue.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxWeatherBuildSubsystem.generated.h"

class ULxWeatherView;

/** 天气构建的单步工作。分开发射器注册、预初始化和实际启用。 */
enum class ELxWeatherBuildJob : uint8
{
	RoofTexture,
	RainMaterial,
	SnowMaterial,
	RainEmitter,
	SnowEmitter,
	Lightning,
	PrepareRain,
	PrepareSnow,
	MistVolume,
	ReferenceRain
};

/** 每个图形世界独立分帧构建天气对象，与玩法 Actor 创建队列分别调度。 */
UCLASS(meta=(DisplayName="天气对象构建系统"))
class ULxWeatherBuildSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 在目标视图仍有效时执行一项天气构建工作。 */
	bool Enqueue(ULxWeatherView& View, ELxWeatherBuildJob Job);

	/** 按顺序每帧只处理一项，执行期间追加的工作进入队尾。 */
	virtual void Tick(float DeltaTime) override;

	/** 队列空时不调度。 */
	virtual bool IsTickable() const override;

	/** 在帧分析中标识天气构建队列。 */
	virtual TStatId GetStatId() const override;

protected:
	/** 仅在运行时世界提供构建服务。 */
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

	/** 世界退出时丢弃未执行的工作。 */
	virtual void Deinitialize() override;

private:
	/** 仅保存视图弱引用，不在退图后延长对象生命周期。 */
	TQueue<TPair<TWeakObjectPtr<ULxWeatherView>, ELxWeatherBuildJob>> PendingJobs;
};
