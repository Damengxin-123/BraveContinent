#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxWeatherView.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class ALxRainShelter;
struct FLxLocalWeather;
struct FLxWeatherFront;
class ULocalFogVolumeComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class ULxWeatherBuildSubsystem;
enum class ELxWeatherBuildJob : uint8;

/** 本地天空和降水表现，复用实例批次并跟随玩家视点。 */
UCLASS(meta=(DisplayName="局部天气表现"))
class ULxWeatherView : public UActorComponent
{
	GENERATED_BODY()
public:
	/** 配置运行更新和共享网格。 */
	ULxWeatherView();
	/** 仅图形客户端初始化运行组件。 */
	virtual void BeginPlay() override;
	/** 退出当前视图时清空临时天气参数。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 按世界时钟更新云影、雨雪与局部闪光。 */
	virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
private:
	friend class ULxWeatherBuildSubsystem;

	/** 记录单个降水发射器下一步要做的工作，防止重复排队。 */
	struct FEmitterState
	{
		/** 最新天气要求该发射器工作。 */
		bool bWanted = false;
		/** 已向 Niagara 提交过预热。 */
		bool bPrepared = false;
		/** 预初始化或启用正在排队。 */
		bool bQueued = false;
		/** 上次提交到发射器的降水强度。 */
		float Amount = -1.00f;
	};

	/** 当前雨雾格点需要的外观和位置。 */
	struct FMistTarget
	{
		/** 雾体中心的水平位置（米）。 */
		FVector2D CenterMeters;
		/** 雾体格点尺寸（米）。 */
		double StepMeters;
		/** 地表未流送时使用的标高（米）。 */
		double GroundMeters;
		/** 格点降水强度。 */
		float Amount;
		/** 使用降雪的雾体颜色和密度。 */
		bool bSnow;
	};

	/** 提交一项天气视图构建任务。 */
	bool QueueBuildJob(ELxWeatherBuildJob Job);
	/** 每次仅构建、预初始化或启用一个天气对象。 */
	void RunBuildJob(ELxWeatherBuildJob Job);
	/** 构造共用遮雨高度图的降水材质实例。 */
	UMaterialInstanceDynamic* BuildPrecipitationMaterial(UMaterialInterface* Material);
	/** 分别创建本地雨丝和雪花的发射器。 */
	UNiagaraComponent* BuildEmitter(UMaterialInstanceDynamic* Material, float Lifetime, FVector2D MinSize, FVector2D MaxSize);
	/** 根据最新雨雪状态安排预初始化或启用。 */
	void RequestEmitter(UNiagaraComponent& Emitter, FEmitterState& State, float Amount,
		float MaximumSpawnRate, ELxWeatherBuildJob Job);
	/** 先预初始化实例，等下一个工作帧再按需启用。 */
	void AdvanceEmitter(UNiagaraComponent* Emitter, FEmitterState& State);
	/** 仅在容量不足时，安排下一个雾体。 */
	void QueueNextMist();
	/** 将雾体移动到格点，并更新本次雾的可视参数。 */
	void ApplyMistTarget(ULocalFogVolumeComponent& Mist, const FMistTarget& Target);
	/** 构造用于开发对照的旧球体雨幕组件。 */
	void BuildReferenceRain();

	/** 更新地表雨雾，沿岸采样与实际雨量共用遮罩。 */
	void UpdatePrecipitationMist(const TArray<FLxWeatherFront>& Fronts,FVector Camera);
	/** 复用的局部雾体，由世界坐标格点定位。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULocalFogVolumeComponent>> MistVolumes;
	/** 当前天气需要的格点，排队任务执行时读取最新结果。 */
	TArray<FMistTarget> MistTargets;
	/** 当前视图只保留一个待补充雾体的请求。 */
	bool bMistQueued = false;
	/** 下次更新雨雾的位置和浓度的世界时间。 */
	double NextMistUpdate = 0.00;
	/** 降水复用共享的基础网格。 */
	UPROPERTY()
	TObjectPtr<UStaticMesh> Sphere;
	/** 天空和地面云影共用的天气区域参数定义。 */
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> WeatherParameters;
	/** 当前游戏世界独立的材质参数，不改动资源默认值。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollectionInstance> SkyParameters;
	/** 透光雨丝随视点距离软化。 */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> RainMaterial;
	/** 摄像机附近的雪花实例。 */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Snowflakes;
	/** 次近景使用柔边白色雪晶材质。 */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SnowMaterial;
	/** 携带本地遮挡参数的雪花材质实例。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FlakeMaterial;
	/** 摄像机附近的雨丝实例。 */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Drops;
	/** 实验对照使用的旧球体批次。 */
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> ReferenceDrops;
	/** 正在等待构建开发对照组件。 */
	bool bReferenceQueued = false;
	/** 仅在开发对照模式下重现上一版雨丝的位置和材质。 */
	void UpdateReferenceRain(FVector Camera,const FLxLocalWeather& Weather,double Seconds);
	/** 最近一次提交到 GPU 的水平风速。 */
	FVector2D LastRainWind = FVector2D(MAX_dbl,MAX_dbl);
	/** 雨丝发射器的请求状态。 */
	FEmitterState RainState;
	/** 雪花发射器的请求状态。 */
	FEmitterState SnowState;
	/** 速度对齐的 GPU 面片雨幕。 */
	UPROPERTY()
	TObjectPtr<UNiagaraSystem> RainSystem;
	/** 仅本地视图使用的屋顶高度图。 */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> RoofTexture;
	/** 当前视图的雨丝材质。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DropMaterial;
	/** 分帧构建中的遮雨采样，全部完成后才交给着色器。 */
	TArray<float> PendingHeights;
	/** 本轮采样涉及的额外薄屋顶。 */
	TArray<TWeakObjectPtr<ALxRainShelter>> Covers;
	/** 本轮采样的世界坐标中心。 */
	FVector SamplingOrigin = FVector::ZeroVector;
	/** 本轮采样沿雨向的水平投影。 */
	FVector2D SamplingSlope = FVector2D::ZeroVector;
	/** 下一行采样索引，负数表示没有采集任务。 */
	int32 NextRow = INDEX_NONE;
	/** 下一次例行刷新屋顶的实际时间。 */
	double RefreshAt = 0.00;
	/** 更新局部雨幕参数并分摊遮雨采样。 */
	void UpdatePrecipitation(FVector Camera,const FLxLocalWeather& Weather);
	/** 按帧积分的水平风偏，避免高年份时风速微调导致粒子跳动。 */
	FVector2D WindOffset = FVector2D::ZeroVector;
	/** 瞬时云间放电的照明。 */
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Flash;
};
