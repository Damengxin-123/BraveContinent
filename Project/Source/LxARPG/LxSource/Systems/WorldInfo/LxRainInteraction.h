#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxRainInteraction.generated.h"

class UBoxComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;

/** 给不参与碰撞的薄布篷或屋顶补充雨水遮挡，不改变角色通行。 */
UCLASS(meta=(DisplayName="遮雨范围"), HideCategories=(Replication,Networking,Input,Collision))
class ALxRainShelter : public AActor
{
	GENERATED_BODY()
public:
	/** 创建仅供设计者调整的盒形范围。 */
	ALxRainShelter();
	/** 采样时读取实际旋转和尺寸。 */
	UPROPERTY(VisibleAnywhere, Category="天气|遮雨",DisplayName="遮雨盒")
	TObjectPtr<UBoxComponent> Cover;
};

/** 地形、屋顶与额外遮雨盒的统一采样。 */
namespace LxRain
{
	/** 返回沿雨向的最高接雨表面标高（引擎坐标厘米），无表面时返回负无限远。 */
	double SurfaceHeight(UWorld& World,FVector Point,FVector2D Slope,const TArray<TWeakObjectPtr<ALxRainShelter>>& Shelters);
}

/** 固定于低洼石板的水洼，累积降雨、退水并响应行人。 */
UCLASS(BlueprintType,meta=(DisplayName="雨水洼地"),HideCategories=(Replication,Networking,Input,Collision))
class ALxRainPuddle : public AActor
{
	GENERATED_BODY()
public:
	/** 创建朝下的湿地贴花，仅在游玩时显示。 */
	ALxRainPuddle();
	/** 初始化当前实例独立的湿润和水纹参数。 */
	virtual void BeginPlay() override;
	/** 从当前地点的实际雨量更新积水与脚步水纹。 */
	virtual void Tick(float DeltaSeconds) override;
	/** 水洼的大致半径，单位为米。 */
	UPROPERTY(EditAnywhere,Category="天气|积水",meta=(DisplayName="半径（米）",ClampMin="0.30",ClampMax="6.00"))
	float RadiusMeters=1.50f;
	/** 当前地表的湿润度。 */
	UPROPERTY(Transient,VisibleInstanceOnly,BlueprintReadOnly,Category="天气|积水",DisplayName="湿润度")
	float Wetness=0.00f;
	/** 当前低洼处的积水比例。 */
	UPROPERTY(Transient,VisibleInstanceOnly,BlueprintReadOnly,Category="天气|积水",DisplayName="积水量")
	float Water=0.00f;
	/** 行人经过水面时产生一圈扩散水纹。 */
	UFUNCTION(BlueprintCallable,Category="天气|积水",meta=(DisplayName="触发踩水波纹"))
	void Footstep(FVector Location);
private:
	/** 接收水洼材质的地面投影。 */
	UPROPERTY()
	TObjectPtr<UDecalComponent> Surface;
	/** 此洼地独立的材质实例。 */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;
	/** 上一次每位行人落脚的位置。 */
	TMap<TWeakObjectPtr<AActor>,FVector> Footprints;
};
