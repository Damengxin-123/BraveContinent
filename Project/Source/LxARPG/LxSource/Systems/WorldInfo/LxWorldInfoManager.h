#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LxWorldTimeSaveData.h"
#include "LxWorldTimeSyncState.h"
#include "LxWorldInfoManager.generated.h"

/** 世界历法按每三个月划分的季节。 */
UENUM(BlueprintType, meta=(DisplayName="世界季节"))
enum class ELxWorldSeason : uint8
{
	Spring UMETA(DisplayName="春季"),
	Summer UMETA(DisplayName="夏季"),
	Autumn UMETA(DisplayName="秋季"),
	Winter UMETA(DisplayName="冬季")
};

class ULxSaveManager;
/** 读档、调时或自然推进后通知场景和蓝图更新。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxWorldTimeChanged, double, TotalGameSeconds);

/** 游戏实例持有的世界信息管理器，目前负责跨地图时间及存档同步。 */
UCLASS(BlueprintType, meta=(DisplayName="游戏世界信息管理器"))
class LXARPG_API ULxWorldInfoManager : public UObject
{
	GENERATED_BODY()
public:
	/** 切换存档来源并恢复时间；后续成功读档自动同步。 */
	void Initialize(ULxSaveManager* InSaveManager);
	/** 解除存档事件并停止更新。 */
	void Deinitialize();
	/** 垃圾回收前解除计时和事件注册。 */
	virtual void BeginDestroy() override;
	/** 返回所属游戏实例当前世界，避免持有旧关卡。 */
	virtual UWorld* GetWorld() const override;
	/** 推进历法，遵循世界暂停和时间膨胀。 */
	void Tick(float DeltaTime);
	/** 在可写游戏会话或单机编辑器无存档预览中计时。 */
	bool IsTickable() const;
	/** 获取当前世界时间快照。 */
	UFUNCTION(BlueprintPure, Category="世界信息|时间", meta=(DisplayName="获取世界时间"))
	FLxWorldTimeSaveData GetWorldTime() const { return WorldTime; }
	/** 获取当天小数小时，范围为零到二十四且不包含二十四。 */
	UFUNCTION(BlueprintPure, Category="世界信息|时间", meta=(DisplayName="获取当前小时"))
	double GetTimeOfDayHours() const;
	/** 夜间玩法统一使用现有世界历法，每日 18 时开始、次日 6 时结束。 */
	UFUNCTION(BlueprintPure, Category="世界信息|时间", meta=(DisplayName="当前是否夜间"))
	bool IsNightTime() const { const double Hour = GetTimeOfDayHours(); return Hour >= 18.00 || Hour < 6.00; }
	/** 获取从一开始的游戏天数。 */
	UFUNCTION(BlueprintPure, Category="世界信息|时间", meta=(DisplayName="获取当前天数"))
	int64 GetDayNumber() const;
	/** 将同一时刻的累计天数换算为从一开始的年、月、日及四季。 */
	UFUNCTION(BlueprintPure, Category="世界信息|时间", meta=(DisplayName="获取世界日期"))
	void GetCalendarDate(UPARAM(DisplayName="年份") int64& Year, UPARAM(DisplayName="月份") int32& Month,
		UPARAM(DisplayName="日期") int32& Day, UPARAM(DisplayName="季节") ELxWorldSeason& Season) const;
	/** 设置累计时间；只读会话或无效数值返回失败。 */
	UFUNCTION(BlueprintCallable, Category="世界信息|时间", meta=(DisplayName="设置累计游戏秒数"))
	bool SetTotalGameSeconds(double InSeconds);
	/** 设置当天小时并保留天数，用于调试或剧情跳时。 */
	UFUNCTION(BlueprintCallable, Category="世界信息|时间", meta=(DisplayName="设置当天时间"))
	bool SetTimeOfDayHours(double InHours);
	/** 设置时间流速，零表示停止自然推进。 */
	UFUNCTION(BlueprintCallable, Category="世界信息|时间", meta=(DisplayName="设置时间流速"))
	bool SetTimeScale(double InScale);
	/** 单独暂停历法；该临时状态不写入存档。 */
	UFUNCTION(BlueprintCallable, Category="世界信息|时间", meta=(DisplayName="设置世界时间暂停"))
	void SetTimePaused(bool bPaused);
	/** 查询历法是否处于手动暂停状态。 */
	UFUNCTION(BlueprintPure, Category="世界信息|时间", meta=(DisplayName="世界时间是否暂停"))
	bool IsTimePaused() const { return bTimePaused; }
	/** 时间变化事件，太阳和界面可订阅同一来源。 */
	UPROPERTY(BlueprintAssignable, Category="世界信息|时间", meta=(DisplayName="世界时间变化"))
	FLxWorldTimeChanged OnTimeChanged;
	/** 跨游戏分钟时发送最终时刻；跳时不补发中间分钟。 */
	UPROPERTY(BlueprintAssignable, Category="世界信息|时间", meta=(DisplayName="游戏分钟变化"))
	FLxWorldTimeChanged OnMinuteChanged;
	/** 进入新小时或从其他小时恢复时通知。 */
	UPROPERTY(BlueprintAssignable, Category="世界信息|时间", meta=(DisplayName="游戏小时变化"))
	FLxWorldTimeChanged OnHourChanged;
	/** 只在日期改变时触发，允许读档回到之前的日期。 */
	UPROPERTY(BlueprintAssignable, Category="世界信息|时间", meta=(DisplayName="游戏日期变化"))
	FLxWorldTimeChanged OnDayChanged;
	/** 仅在昼夜状态切换时通知场景管理器及夜间资源。 */
	FSimpleMulticastDelegate OnDayNightChanged;
	/** 设置场景提供的临时测试倍率；最后配置的来源生效，不叠乘且不写入存档。 */
	void SetTestTimeSpeedMultiplier(UObject* Source, double InMultiplier);
	/** 仅撤销指定来源自己的倍率，防止旧太阳卸载时清除新太阳设置。 */
	void ClearTestTimeSpeedMultiplier(const UObject* Source);
	/** 来源失效或离开当前世界后自动恢复正常流速。 */
	double GetTestTimeSpeedMultiplier() const;
	/** 为本世界的休息会话开启或关闭临时加速，多位玩家开启时保持同一个倍率。 */
	bool SetRestTimeAcceleration(UObject* Source, bool bAccelerated);
	/** 采集服务器时钟锚点，访客按服务器时钟平滑推进且不写入本机地图档。 */
	FLxWorldTimeSyncState CaptureNetworkTime() const;
	/** 仅客户端接收主机时钟；切换世界后旧锚点自动失效。 */
	void ApplyNetworkTime(const FLxWorldTimeSyncState& State);
	/** 按世界米制坐标查询局部天气。 */
	UFUNCTION(BlueprintPure, Category="世界信息|天气", meta=(DisplayName="查询指定位置天气"))
	FLxLocalWeather GetLocalWeather(FVector2D LocationMeters) const;
	/** 获取可用于远景云影及天空表现的全部活动天气区域。 */
	UFUNCTION(BlueprintPure, Category="世界信息|天气", meta=(DisplayName="获取活动天气区域"))
	TArray<FLxWeatherFront> GetWeatherFronts() const;
private:
	/** 时间推进、调时、读档及网络校时共用同一套分级事件。 */
	void PublishTime();
	/** 上一次已分发的时刻，使用累计游戏秒数，负值代表初次同步。 */
	double PublishedSeconds = -1.00;
	/** 使用引擎同步的服务器秒数推算当前历法，并通知太阳和界面。 */
	void UpdateNetworkTime();
	/** 当前客户端世界收到的最新主机时钟锚点。 */
	FLxWorldTimeSyncState NetworkTime;
	/** 锚点仅对接收它的世界有效，防止返回菜单或换主机后继续使用旧时间。 */
	TWeakObjectPtr<UWorld> NetworkTimeWorld;
	/** 从成功载入的存档恢复时间，不反向修改只读菜单存档。 */
	void RestoreTime();
	/** 保存前提交最新时间，覆盖直接保存和退出保存入口。 */
	void CaptureTime();
	/** 判断是否允许修改当前会话时间。 */
	bool CanModifyTime() const;
	/** 单机编辑器中预览场景时允许时钟自然推进，预览不写入存档。 */
	bool CanPreviewUnsavedTime() const;
	/** 计算用于本机推进和网络同步的实时流速。 */
	double GetEffectiveTimeScale() const;
	/** 当前世界的唯一运行时间状态。 */
	UPROPERTY(Transient, VisibleAnywhere, Category="世界信息|时间", meta=(DisplayName="运行时间"))
	FLxWorldTimeSaveData WorldTime;
	/** 存档管理器由游戏实例持有，不延长旧会话生命周期。 */
	TWeakObjectPtr<ULxSaveManager> SaveManager;
	/** 临时暂停标志，切档时清除。 */
	bool bTimePaused = false;
	/** 临时倍率的场景来源，弱引用避免跨地图延长太阳生命周期。 */
	TWeakObjectPtr<UObject> TestTimeSpeedSource;
	/** 仅乘在运行计时上，存档始终保留原始基础流速。 */
	double TestTimeSpeedMultiplier = 1.0;
	/** 正在加速的休息会话，仅保留弱引用且不写入地图档。 */
	TSet<TWeakObjectPtr<UObject>> RestTimeSources;
};
