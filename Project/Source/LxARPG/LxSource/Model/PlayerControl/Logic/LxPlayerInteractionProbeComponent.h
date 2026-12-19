#pragma once
#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxPlayerInteractionProbeComponent.generated.h"
class ULxInteractableComponent;
class ALxRestSeat;
class ULxRestWidget;
class ULxWorldInfoManager;
class USceneComponent;
class USphereComponent;
class ACharacter;

/** 玩家侧统一探测被动交互范围；目标对象不需要检测 Tick。 */
UCLASS(ClassGroup=(Interaction), meta=(BlueprintSpawnableComponent, DisplayName="角色交互组件"))
class LXARPG_API ULxPlayerInteractionProbeComponent : public ULxCharacterComponentBase
{
    GENERATED_BODY()
public:
	/** 探测和会话共享同一功能标识。 */
	virtual ELxCharacterFeature GetCharacterFeature() const override { return ELxCharacterFeature::Interaction; }
    /** 为驾驶位或伙伴创建被动范围，跟随指定部件并保持以米为单位的世界半径。 */
    static USphereComponent* CreatePassiveRange(USceneComponent* Parent, float RadiusMeters);
    /** 以当前角色胶囊和被动范围即时复核，供主机提交交互前调用。 */
    static bool IsInPassiveRange(const USphereComponent* Range, const ACharacter* Character);
    /** 在移动更新后进行低频范围查询。 */
    ULxPlayerInteractionProbeComponent();
    /** 启动时应用探测间隔。 */
    virtual void BeginPlay() override;
    /** 查询当前角色胶囊覆盖的已登记交互形状。 */
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    /** 退出、销毁或离开会话时通知候选对象。 */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** 兼顾移动响应与静止玩家周围的动态范围变化。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互探测", meta=(DisplayName="探测间隔（秒）", Units="s", ClampMin="0.01"))
    float QueryIntervalSeconds = 0.05f;
private:
	friend class ULxCharacterDataTransactionComponent;
	friend class ALxPlayerCharacter;
	/** 玩家交互模块，由角色绑定输入源。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxPlayerInteractionModule> InteractionModule;
    /** 上一次确认的对象集合，用于合并多个范围和通知离开。 */
    TSet<TWeakObjectPtr<ULxInteractableComponent>> PreviousProviders;
    /** 向旧对象发送离开并清空弱引用。 */
    void ClearDetectedProviders();

	/** 结束交互时释放座位、时钟和本地界面。 */
	void ShutdownSeat();
	/** 复用探测定时检查控制权和角色生死。 */
	void CheckSeat();
public:
	/** 同步座位和本玩家的加速状态。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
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
	/** 当前是否已应用本地坐下表现。 */
	bool bHasAppliedPose = false;
	/** 当前本地休息界面。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxRestWidget> RestWidget;
};
