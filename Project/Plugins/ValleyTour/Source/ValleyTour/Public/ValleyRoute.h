#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ValleyRoute.generated.h"

class UDataLayerAsset;
class UWorldPartitionStreamingSourceComponent;

/** 在洞口附近加载山腹，在升降台或试玩快捷点预加载目的地。 */
UCLASS(DisplayName="天柱山游历", HideCategories=(Replication,Physics,Rendering,Collision,Navigation,LOD))
class VALLEYTOUR_API AValleyRoute : public AActor
{
    GENERATED_BODY()
public:
    /** 构造常驻的预加载源。 */
    AValleyRoute();
    /** 初始化本地试玩输入与区域定时检查。 */
    virtual void BeginPlay() override;
    /** 卸载地图时清理定时检查。 */
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    /** 山腹主体和灯光共同使用的运行时数据层。 */
    UPROPERTY(EditAnywhere, Category="山腹", meta=(DisplayName="地下城数据层"))
    TObjectPtr<UDataLayerAsset> Interior;
    /** 前五项为港城、山脚、雪谷和升降台，其余为海岛落脚点的地板坐标，单位米。 */
    UPROPERTY(EditAnywhere, Category="山腹", meta=(DisplayName="游历地点（米）"))
    TArray<FVector> Landings;
    /** 与各海岛落脚点对应的地名，用于到达提示。 */
    UPROPERTY(EditAnywhere,Category="海岛",meta=(DisplayName="海岛地名"))
    TArray<FName> IslandNames;
    /** 到达岛屿时朝向泊位、林间道路或主峰，单位为度。 */
    UPROPERTY(EditAnywhere,Category="海岛",meta=(DisplayName="登岛朝向（度）"))
    TArray<float> IslandAngles;
    /** 请求一处地点，目标区块与落点碰撞就绪后再移动。 */
    UFUNCTION(BlueprintCallable,Category="山腹",meta=(DisplayName="前往游历地点"))
    void Travel(int32 Index);
    /** 蓝图可用来更新到达提示。 */
    UFUNCTION(BlueprintImplementableEvent,Category="山腹",meta=(DisplayName="抵达游历地点"))
    void Arrived(int32 Index);
private:
    /** 仅在移动前后临时开启的流送源。 */
    UPROPERTY() TObjectPtr<UWorldPartitionStreamingSourceComponent> Source;
    /** 区域检查计时器。 */
    FTimerHandle Watch;
    /** 当前等待的地点序号。 */
    int32 Destination = INDEX_NONE;
    /** 目的地请求时间，单位秒。 */
    double StartTime=0.00;
    /** 上一次抵达时间，用于等待玩家流送源接手。 */
    double ArrivalTime=-10.00;
    /** 避免反复切换层状态。 */
    bool bInside=false;
    /** 最近提示过的升降台。 */
    int32 LastLift=INDEX_NONE;
    /** 在山腹附近切换数据层，完成已准备好的行程。 */
    void UpdateZone();
    /** 试玩时切换到下一个主要地点。 */
    void NextStop();
    /** 本地试玩时按地名顺序巡游各岛，最后返回港城。 */
    void NextIsland();
    /** 仅在升降台附近使用双向升降。 */
    void UseLift();
};
