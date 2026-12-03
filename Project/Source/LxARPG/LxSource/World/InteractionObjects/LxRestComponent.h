#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxRestComponent.generated.h"

class ALxRestSeat;
class ULxRestWidget;
class ULxWorldInfoManager;

/** 玩家休息状态、座位占用和临时时间倍率的生命周期。 */
UCLASS(meta=(DisplayName="玩家休息组件", Category="交互"))
class LXARPG_API ULxRestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 开启状态复制，仅在权威端坐下期间启用更新。 */
	ULxRestComponent();
	/** 复制使用中的座位和本人请求的加速状态。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 角色离开世界时释放座位、界面和临时时钟倍率。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 角色死亡或失去控制时自动退出休息。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 提交休息交互，服务器重新检查交互树、范围和座位。 */
	void RequestRest(ALxRestSeat* Seat, int32 NodeIndex, int32 TreeRevision);
	/** 查询角色当前是否坐在休息座位上。 */
	UFUNCTION(BlueprintPure, Category="休息", meta=(DisplayName="是否正在休息"))
	bool IsResting() const { return ActiveSeat != nullptr; }
	/** 查询本人开启的世界时钟加速。 */
	UFUNCTION(BlueprintPure, Category="休息", meta=(DisplayName="休息时间是否加速"))
	bool IsTimeAccelerated() const { return bTimeAccelerated; }
	/** 保存站立位置，读档时可站在椅旁安全恢复。 */
	FTransform GetStandingTransformForSave() const;
	/** 结束本次休息并停止本人触发的时间加速。 */
	UFUNCTION(BlueprintCallable, Category="休息", meta=(DisplayName="结束休息"))
	void StopRest();
	/** 在休息期间切换世界时钟加速。 */
	UFUNCTION(BlueprintCallable, Category="休息", meta=(DisplayName="切换休息时间加速"))
	void ToggleTimeAcceleration();

private:
	/** 只接受调用者角色拥有的请求，并在权威端复核交互。 */
	UFUNCTION(Server, Reliable)
	void ServerRequestRest(ALxRestSeat* Seat, int32 NodeIndex, int32 TreeRevision);
	/** 所有者客户端请求起身。 */
	UFUNCTION(Server, Reliable)
	void ServerStopRest();
	/** 所有者客户端请求切换当前休息会话的倍率。 */
	UFUNCTION(Server, Reliable)
	void ServerToggleTimeAcceleration();
	/** 按复制状态应用动画、碰撞和本地界面。 */
	UFUNCTION()
	void OnRep_ActiveSeat();
	/** 更新本地时间加速入口。 */
	UFUNCTION()
	void OnRep_TimeAccelerated();
	/** 查找当前游戏实例的世界时钟。 */
	ULxWorldInfoManager* GetWorldClock() const;

	/** 当前座位引用，供客户端播放与座位匹配的动画。 */
	UPROPERTY(ReplicatedUsing=OnRep_ActiveSeat)
	TObjectPtr<ALxRestSeat> ActiveSeat;
	/** 本角色是否已请求 500% 流速。 */
	UPROPERTY(ReplicatedUsing=OnRep_TimeAccelerated)
	bool bTimeAccelerated = false;
	/** 休息前世界位置，用作起身的安全位置。 */
	FTransform StandingTransform;
	/** 休息前胶囊碰撞方式，供起身时恢复。 */
	ECollisionEnabled::Type StandingCollision = ECollisionEnabled::QueryAndPhysics;
	/** 当前是否已应用本地坐下表现。 */
	bool bHasAppliedPose = false;
	/** 保持原动画蓝图、单节点动画或自定义动画模式。 */
	uint8 StandingAnimationMode = 0;
	/** 当前本地休息界面。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxRestWidget> RestWidget;
};
