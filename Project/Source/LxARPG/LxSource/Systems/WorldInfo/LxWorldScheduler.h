#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxHotspotGrid.h"
#include "LxWorldScheduler.generated.h"

/** 严格时序任务先执行，其他任务在帧预算内分批处理。 */
UENUM(BlueprintType, meta=(DisplayName="任务优先级"))
enum class ELxWork : uint8
{
    Critical UMETA(DisplayName="关键时序"),
    Gameplay UMETA(DisplayName="常规玩法"),
    Scene UMETA(DisplayName="场景事务"),
    Background UMETA(DisplayName="后台事务")
};

/** 蓝图只在创建任务的世界内持有句柄，不将运行任务写入地图存档。 */
USTRUCT(BlueprintType, meta=(DisplayName="时间任务句柄"))
struct LXARPG_API FLxTimeTask
{
    GENERATED_BODY()
    /** 登记时的世界，保护切图后恰好同号的新任务。 */
    UPROPERTY(Transient)
    TWeakObjectPtr<UWorld> World;
    /** 当前世界内的任务序号。 */
    UPROPERTY(Transient)
    uint64 Id = 0;
};

/** 周期和单次回调以实际游戏时间为准。 */
DECLARE_DYNAMIC_DELEGATE_OneParam(FLxTimedEvent, double, GameSeconds);

/** 高频事务按业务合批，避免每个角色单独申请计时器。 */
enum class ELxPulse : uint8 { Effects, Recovery, IndependentAI, Count };

/** 每个游戏世界独立的时间调度器，不持有场景对象的强引用。 */
UCLASS(BlueprintType, Transient, meta=(DisplayName="世界事务调度"))
class LXARPG_API ULxWorldScheduler final : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** 常规逻辑最小分发间隔，单位秒。 */
    static constexpr double Slice = 0.10;
    /** 注册周期或单次任务；回调以弱对象绑定，周期按游戏秒计算。 */
    uint64 Add(UObject* Owner, FSimpleDelegate Action, double Seconds, ELxWork Priority, bool Repeat = true);
    /** 注销待执行或已入队任务。 */
    void Cancel(uint64 Id);
    /** 修改周期并从当前时间重新排期，零表示暂停。 */
    void Change(uint64 Id, double Seconds);
    /** 将指定的剧情或战斗对象作为额外热点，随对象移动；玩家由本系统自动收集。 */
    UFUNCTION(BlueprintCallable, Category="时间调度|热点", meta=(DisplayName="设置额外热点来源"))
    void SetHotspotSource(UPARAM(DisplayName="场景对象") AActor* Source, UPARAM(DisplayName="启用") bool bEnabled);
    /** 本世界固定区域的热点管理器。 */
    FLxHotspotGrid& Regions() { return Grid; }
    /** 直接进入跨帧队列，返回可取消的单次任务句柄。 */
    uint64 Enqueue(UObject* Owner, FSimpleDelegate Action, ELxWork Priority);
    /** 查询任务是否仍在等待或循环中。 */
    bool Contains(uint64 Id) const { return Jobs.Contains(Id); }
    /** 共享玩家快照，排除观察者。 */
    void CollectPlayers(TArray<const APawn*, TInlineAllocator<4>>& Out);
    /** 每对象每个业务仅一个回调，传入空委托退出该批次。 */
    void Subscribe(ELxPulse Pulse, UObject* Owner, FSimpleDelegate Action = {});
    /** 查询该业务中仍处于活跃队列的对象。 */
    bool Subscribed(ELxPulse Pulse, const UObject* Owner) const;
    /** 登记游戏时间回调；周期任务最短为一个逻辑片，单次任务可精确到帧。 */
    UFUNCTION(BlueprintCallable, Category="时间调度", meta=(DisplayName="注册时间任务", ReturnDisplayName="任务句柄"))
    FLxTimeTask ScheduleEvent(UPARAM(DisplayName="回调事件") FLxTimedEvent Callback,
        UPARAM(DisplayName="间隔（秒）") double Seconds, UPARAM(DisplayName="优先级") ELxWork Priority,
        UPARAM(DisplayName="循环执行") bool bRepeat = true);
    /** 同时修改优先级和周期，零秒暂停，正数从当前时间重新排期。 */
    UFUNCTION(BlueprintCallable, Category="时间调度", meta=(DisplayName="调整时间任务", ReturnDisplayName="已调整"))
    bool AdjustEvent(UPARAM(DisplayName="任务句柄") FLxTimeTask Task,
        UPARAM(DisplayName="新间隔（秒）") double Seconds, UPARAM(DisplayName="优先级") ELxWork Priority);
    /** 取消尚未执行或仍在循环的任务。 */
    UFUNCTION(BlueprintCallable, Category="时间调度", meta=(DisplayName="注销时间任务"))
    void CancelEvent(UPARAM(DisplayName="任务句柄") FLxTimeTask Task);
    /** 当前已推进的逻辑时间片序号，暂停游戏时停止增加。 */
    UFUNCTION(BlueprintPure, Category="时间调度", meta=(DisplayName="获取逻辑时间片序号"))
    int64 GetSliceIndex() const { return SliceIndex; }
    /** 查看跨帧队列中等待分发的条目数量。 */
    UFUNCTION(BlueprintPure, Category="时间调度", meta=(DisplayName="获取待执行条目数"))
    int32 PendingCount() const;
    /** 观察跨帧队列的处理量和软预算使用情况。 */
    UFUNCTION(BlueprintPure, Category="时间调度", meta=(DisplayName="获取上帧普通队列统计"))
    void GetQueueStats(UPARAM(DisplayName="执行数量") int32& Executed,
        UPARAM(DisplayName="耗时（毫秒）") double& Milliseconds) const
    {
        Executed = LastFrameJobs;
        Milliseconds = LastQueueMs;
    }
    /** 每帧处理已到期任务，逻辑时钟停走时不推进。 */
    virtual void Tick(float DeltaTime) override;
    /** 提供性能分析计数器。 */
    virtual TStatId GetStatId() const override;
    /** 切换世界时清理所有队列。 */
    virtual void Deinitialize() override;
private:
    /** 每次重排生成不同序号，旧的队列条目自动失效。 */
    struct FTicket
    {
        /** 任务句柄。 */
        uint64 Id;
        /** 当前排期版本。 */
        uint64 Version;
        /** 首次到期的绝对游戏秒。 */
        double Due;
        /** 按到期时间排序，同一时刻按注册顺序。 */
        bool operator<(const FTicket& Other) const { return Due == Other.Due ? Id < Other.Id : Due < Other.Due; }
    };
    /** 一项业务的唯一运行记录。 */
    struct FJob
    {
        /** 所有者卸载后自动失效。 */
        TWeakObjectPtr<UObject> Owner;
        /** 业务回调。 */
        FSimpleDelegate Action;
        /** 当前周期或单次延迟。 */
        double Period;
        /** 执行优先级。 */
        ELxWork Priority;
        /** 是否循环。 */
        bool Repeat;
        /** 用于取消旧排期。 */
        uint64 Version;
    };
    /** 当前世界内不复用的任务序号。 */
    uint64 Serial = 0;
    /** 按句柄保存任务。 */
    TMap<uint64,FJob> Jobs;
    /** 每个优先级独立按到期时刻排序，帧预算耗尽后条目直接留到下一帧。 */
    TArray<FTicket> Queues[4];
    /** 当前玩家快照对应的游戏秒。 */
    double SampleTime = -1.00;
    /** 同帧各场景管理器共享的弱引用。 */
    TArray<TWeakObjectPtr<APawn>> Players;
    /** 服务器的额外关注点，移除或卸载后不继续持有。 */
    TSet<TWeakObjectPtr<AActor>> ExtraSources;
    /** 固定区域的空间索引。 */
    FLxHotspotGrid Grid;
    /** 上一帧实际调用的普通任务数，含跨帧队列，不含关键事务。 */
    int32 LastFrameJobs = 0;
    /** 上一帧普通队列实际占用的毫秒数。 */
    double LastQueueMs = 0.00;
    /** 上一次已分发的整数时间片。 */
    int64 SliceIndex = 0;
    /** 各批次仅保留正在生效的订阅。 */
    TMap<TWeakObjectPtr<UObject>, FSimpleDelegate> Subscribers[int32(ELxPulse::Count)];
    /** 下次清理失效任务的时间。 */
    double NextCleanup = 0.00;
    /** 批量通知；业务可在回调内退出或重新加入。 */
    void Dispatch(ELxPulse Pulse);
    /** 排除重排前的旧票据和取消后的无效任务。 */
    bool Current(const FTicket& Ticket) const;
    /** 从队列取一项并在回调前完成重排。 */
    bool Execute(int32 Lane, double Now);
};
