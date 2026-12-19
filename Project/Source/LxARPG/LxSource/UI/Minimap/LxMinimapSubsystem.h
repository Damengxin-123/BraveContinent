#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxMinimapTypes.h"
#include "LxMinimapSubsystem.generated.h"

class ULxMinimapMapData;
class ULxMinimapMarkerComponent;
class ULxWorldMapWidget;

/** 按世界隔离小地图数据与标记；不遍历场景，也不创建实时场景捕获。 */
UCLASS(Config=Game, meta=(DisplayName="小地图子系统", Category="HUD|小地图"))
class LXARPG_API ULxMinimapSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
	/** 仅在完成迁移配置并显式启用后建立运行实例。 */
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

    /** 加载当前关卡的地形配置，独立于编辑器与 PIE 的地图名称前缀。 */
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;

    /** 取项目提供的大地图界面蓝图；配置缺失时使用原生基础布局。 */
    UClass* LoadWorldMapWidgetClass() const;

    /** 切换当前区域配置；传空恢复关卡配置或控件蓝图默认配置。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="设置当前地图配置"))
    void SetMapData(ULxMinimapMapData* InMapData) { MapData = InMapData; }

    /** 返回区域覆盖配置，未设置时使用项目为关卡指定的底图。 */
    UFUNCTION(BlueprintPure, Category="HUD|小地图", meta=(DisplayName="获取当前地图配置"))
    ULxMinimapMapData* GetMapData() const { return MapData ? MapData.Get() : LevelMapData.Get(); }

    /** 添加或更新一个运行时地点或任务标记，位置使用米；无效ID会被拒绝。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="添加或更新地图标记"))
    bool SetMarker(const FLxMinimapMarker& Marker);

    /** 删除相同ID的运行时标记；不影响底图中的固定标记。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="移除地图标记"))
    bool RemoveMarker(FName MarkerId);

    /** 返回手动标记及已注册组件标记；任务可见性由每个玩家的界面独立判断。 */
    UFUNCTION(BlueprintPure, Category="HUD|小地图", meta=(DisplayName="获取运行时地图标记"))
    TArray<FLxMinimapMarker> GetMarkers() const;

    /** 由组件生命周期主动注册，使用弱引用避免阻止对象卸载。 */
    void RegisterMarkerComponent(ULxMinimapMarkerComponent* Component);

    /** 组件结束或关卡卸载时注销。 */
    void UnregisterMarkerComponent(ULxMinimapMarkerComponent* Component);

    /** 刷怪点加载时登记标题和米制中心，卸载时传空标题。 */
    void SetFieldTitle(FName SpawnId, const FVector& CenterMeters, const FText& Title);
    /** 获取身边狩猎区域的标题，安全地点保持默认地图名称。 */
    FText FindFieldTitle(const FVector& ObserverMeters) const;

    /** 释放本世界的地图覆盖及运行时引用。 */
    virtual void Deinitialize() override;

private:
    /** 以关卡包路径查找底图资产，多个关卡可各自配置。 */
    UPROPERTY(Config)
    TMap<FString, FSoftObjectPath> LevelMaps;

    /** 继承大地图逻辑基类的界面布局蓝图。 */
    UPROPERTY(Config)
    TSoftClassPtr<ULxWorldMapWidget> WorldMapWidgetClass;

    /** 当前关卡的默认底图，运行时区域覆盖不改变配置。 */
    UPROPERTY(Transient)
    TObjectPtr<ULxMinimapMapData> LevelMapData;
    /** 不持有场景对象，按持久点位保存地名与推荐等级。 */
    TMap<FName, TPair<FVector, FText>> FieldTitles;
    /** 当前关卡或区域的配置覆盖。 */
    UPROPERTY(Transient)
    TObjectPtr<ULxMinimapMapData> MapData = nullptr;

    /** 蓝图按ID管理的运行时标记。 */
    UPROPERTY(Transient)
    TMap<FName, FLxMinimapMarker> RuntimeMarkers;

    /** 已主动注册的组件，不进行全场景搜索。 */
    TSet<TWeakObjectPtr<ULxMinimapMarkerComponent>> MarkerComponents;
};
