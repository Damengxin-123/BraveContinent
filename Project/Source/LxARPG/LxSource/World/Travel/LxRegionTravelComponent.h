#pragma once

#include "Components/ActorComponent.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"
#include "LxRegionTravelComponent.generated.h"

class ALxPlayerCharacter;
class ULxRegionTravelWidget;

/** 管理同关卡通行的目的地区域预加载、权威传送与本地画面恢复。 */
UCLASS(ClassGroup=(Custom), meta=(DisplayName="跨区加载组件"))
class LXARPG_API ULxRegionTravelComponent : public UActorComponent, public IWorldPartitionStreamingSourceProvider
{
	GENERATED_BODY()

public:
	/** 初始化跨区协调及提供者的运行状态。 */
	ULxRegionTravelComponent();

	/** 由已校验的通行入口发起跨区移动，目标位置使用米。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="世界|跨区加载", meta=(DisplayName="跨区传送（米）"))
	bool TravelToRegion(FVector DestinationMeters, FRotator Facing);

	/** 当前玩家处于加载遮罩或传送流程中。 */
	UFUNCTION(BlueprintPure, Category="世界|跨区加载", meta=(DisplayName="正在跨区加载"))
	bool IsTravelling() const { return ActiveId != 0; }

protected:
	/** 每帧校验目的地流送，并等待到位后的帧时间稳定。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 退出世界时移除遮罩和流送源。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 额外请求目的地区域，不移动正常的玩家流送源。 */
	virtual bool GetStreamingSource(FWorldPartitionStreamingSource& OutSource) const override;

private:
	/** 获得服务器的目标后在本地开始遮罩和流送。 */
	UFUNCTION(Client, Reliable)
	void ClientBeginTravel(int32 RequestId, FVector Destination, FRotator Facing);

	/** 客户端已显示遮罩且目的地分区已加载，服务器仍自行校验落点。 */
	UFUNCTION(Server, Reliable)
	void ServerConfirmTravelReady(int32 RequestId);

	/** 告知本地实际落点，失败时恢复原画面。 */
	UFUNCTION(Client, Reliable)
	void ClientCompleteTravel(int32 RequestId, bool bSucceeded, FVector ActualLocation);

	/** 建立一次传送的状态及本地界面。 */
	void BeginTravel(int32 RequestId, ALxPlayerCharacter* Character, const FVector& Destination, const FRotator& Facing);

	/** 清理本次流程占用的流送源、界面和输入状态。 */
	void ClearTravel();

	/** 查询目的地需要激活的世界分区网格是否已经到位。 */
	bool IsDestinationReady() const;

	/** 权威端把仍然存活的原角色放到已加载的目的地。 */
	void CommitTravel(ALxPlayerCharacter& Character);

	/** 处理成功或失败的本地确认，并维持已到位的流送源。 */
	void CompleteTravel(bool bSucceeded, const FVector& ActualLocation);

	/** 测量画面帧间隔并推动最终的画面恢复。 */
	void UpdateLocalScreen(double Now, bool bDestinationReady);

	/** 可选的项目专用界面，留空采用内置布局。 */
	UPROPERTY(EditDefaultsOnly, Category="界面|跨区加载", meta=(DisplayName="加载界面类型"))
	TSubclassOf<ULxRegionTravelWidget> LoadingWidgetClass;

	/** 只在本地视口存活的加载界面。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxRegionTravelWidget> LoadingWidget;

	/** 核对传送过程中没有换人、死亡或退出游戏。 */
	TWeakObjectPtr<ALxPlayerCharacter> TravellingCharacter;

	/** 提供给引擎的目的地，使用引擎厘米坐标。 */
	FVector TargetLocation = FVector::ZeroVector;

	/** 目的地和最终镜头的朝向。 */
	FRotator TargetFacing = FRotator::ZeroRotator;

	/** 权威端实际接受的落点，使用引擎厘米坐标。 */
	FVector ArrivedLocation = FVector::ZeroVector;

	/** 用于丢弃过时的通知和确认。 */
	int32 ActiveId = 0;

	/** 服务器为每次传送分配的递增标识。 */
	int32 TravelSequence = 0;

	/** 本地或权威端开始流程的真实时间。 */
	double StartedAt = 0.0;
	/** 测量帧间隔的上一帧真实时间。 */
	double LastFrameAt = 0.0;
	/** 收到权威端成功确认的真实时间。 */
	double ArrivedAt = 0.0;
	/** 首次确认本地角色和落地区域都已到位的真实时间。 */
	double SettlingSince = 0.0;

	/** 进入流程前的帧率预算，允许本机正常的低帧率档位。 */
	double StableFrameLimit = 0.0;

	/** 当前连续平稳帧累计的时长。 */
	double StableSeconds = 0.0;

	/** 拥有者已确认遮罩和目的地资源。 */
	bool bClientReady = false;

	/** 权威端已成功安置玩家。 */
	bool bArrived = false;

	/** 本地已确认过落点，之后的落地或碰撞修正无需重新等待同步。 */
	bool bLocalArrivalConfirmed = false;

	/** 已登记额外流送源，结束时仅注销一次。 */
	bool bSourceRegistered = false;

	/** 遮罩有机会绘制后才启用额外流送请求。 */
	bool bPreloadStarted = false;
};
