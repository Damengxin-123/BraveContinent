#include "LxWorldScheduler.h"
#include "LxWorldInfoManager.h"
#include "LxSource/Systems/LxGameInstanceSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpectatorPawn.h"
#include "LxSource/Core/Database/LxConstValue.h"
#include "HAL/IConsoleManager.h"

namespace LxSchedule
{
    /** 普通队列的每帧软预算，单位毫秒。 */
    static TAutoConsoleVariable<float> Budget(TEXT("lx.Schedule.BudgetMs"), 1.00f, TEXT("普通任务每帧预算（毫秒）"));
    /** 普通队列每帧执行数量上限。 */
    static TAutoConsoleVariable<int32> Limit(TEXT("lx.Schedule.MaxJobs"), 64, TEXT("普通任务每帧数量上限"));
}

FLxTimeTask ULxWorldScheduler::ScheduleEvent(FLxTimedEvent Callback, double Seconds, ELxWork Priority, bool bRepeat)
{
    FLxTimeTask Task;
    UObject* Owner = Callback.GetUObject();
    if (!IsValid(Owner) || !Callback.IsBound() || !FMath::IsFinite(Seconds) || Seconds <= 0.00) return Task;
    if (Owner->GetWorld() && Owner->GetWorld() != GetWorld()) return Task;
    Task.World = GetWorld();
    Task.Id = Add(Owner, FSimpleDelegate::CreateWeakLambda(Owner, [Callback, World = Task.World]()
    {
        if (World.IsValid()) Callback.ExecuteIfBound(World->GetTimeSeconds());
    }), bRepeat ? FMath::Max(Slice, Seconds) : Seconds, Priority, bRepeat);
    return Task;
}

bool ULxWorldScheduler::AdjustEvent(FLxTimeTask Task, double Seconds, ELxWork Priority)
{
    FJob* Job = Jobs.Find(Task.Id);
    if (!Job || Task.World.Get() != GetWorld() || Priority > ELxWork::Background ||
        !FMath::IsFinite(Seconds) || Seconds < 0.00) return false;
    Job->Priority = Priority;
    Change(Task.Id, Job->Repeat && Seconds > 0.00 ? FMath::Max(Slice, Seconds) : Seconds);
    return true;
}

void ULxWorldScheduler::CancelEvent(FLxTimeTask Task)
{
    if (Task.World.Get() == GetWorld()) Cancel(Task.Id);
}

uint64 ULxWorldScheduler::Add(UObject* Owner, FSimpleDelegate Action, double Seconds, ELxWork Priority, bool Repeat)
{
    if (!IsInitialized() || !IsValid(Owner) || !Action.IsBound() || Priority > ELxWork::Background ||
        !FMath::IsFinite(Seconds) || Seconds <= 0.00) return 0;
    const uint64 Id = ++Serial;
    // 既有项目中有精确到帧的单次截止时间及小于常规时间片的显式场景配置。
    Jobs.Add(Id, FJob{Owner, MoveTemp(Action), Seconds, Priority, Repeat, 1});
    Queues[int32(Priority)].HeapPush(FTicket{Id, 1, GetWorld()->GetTimeSeconds() + Seconds});
    return Id;
}

uint64 ULxWorldScheduler::Enqueue(UObject* Owner, FSimpleDelegate Action, ELxWork Priority)
{
    if (!IsInitialized() || !IsValid(Owner) || !Action.IsBound() || Priority > ELxWork::Background) return 0;
    const uint64 Id = ++Serial;
    Jobs.Add(Id, FJob{Owner, MoveTemp(Action), 0.00, Priority, false, 1});
    Queues[int32(Priority)].HeapPush(FTicket{Id, 1, GetWorld()->GetTimeSeconds()});
    return Id;
}

void ULxWorldScheduler::Cancel(uint64 Id)
{
    Jobs.Remove(Id);
}

void ULxWorldScheduler::Change(uint64 Id, double Seconds)
{
    FJob* Job = Jobs.Find(Id);
    if (!Job || !FMath::IsFinite(Seconds) || Seconds < 0.00) return;
    ++Job->Version;
    Job->Period = Seconds;
    if (Seconds > 0.00)
        Queues[int32(Job->Priority)].HeapPush(FTicket{Id, Job->Version, GetWorld()->GetTimeSeconds() + Seconds});
}

bool ULxWorldScheduler::Current(const FTicket& Ticket) const
{
    const FJob* Job = Jobs.Find(Ticket.Id);
    return Job && Job->Version == Ticket.Version && Job->Owner.IsValid() && Job->Action.IsBound();
}

bool ULxWorldScheduler::Execute(int32 Lane, double Now)
{
    FTicket Ticket;
    Queues[Lane].HeapPop(Ticket, EAllowShrinking::No);
    FJob* Job = Jobs.Find(Ticket.Id);
    if (!Job || Job->Version != Ticket.Version) return false;
    if (!Job->Owner.IsValid() || !Job->Action.IsBound())
    {
        Cancel(Ticket.Id);
        return false;
    }
    // 复制委托后允许回调注销自身、切档或新增任务，不跨回调保留容器地址。
    FSimpleDelegate Call = Job->Action;
    if (Job->Repeat)
    {
        const double Steps = 1.00 + FMath::FloorToDouble(FMath::Max(0.00, Now - Ticket.Due + UE_DOUBLE_SMALL_NUMBER) / Job->Period);
        Ticket.Due += Steps * Job->Period;
        if (Ticket.Due <= Now + UE_DOUBLE_SMALL_NUMBER) Ticket.Due = Now + Slice;
        Queues[Lane].HeapPush(Ticket);
    }
    else Cancel(Ticket.Id);
    return Call.ExecuteIfBound();
}

int32 ULxWorldScheduler::PendingCount() const
{
    int32 Count = 0;
    const double Now = GetWorld()->GetTimeSeconds();
    for (const auto& Lane : Queues)
        for (const auto& Ticket : Lane)
            if (Ticket.Due <= Now + UE_DOUBLE_SMALL_NUMBER && Current(Ticket)) ++Count;
    return Count;
}

void ULxWorldScheduler::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* World = GetWorld();
    if (!World || DeltaTime <= 0.00f || !World->IsGameWorld() || World->bIsTearingDown || World->IsPaused()) return;
    // 历法使用自身倍率，战斗和排期只读取未乘以休息倍率的游戏运行秒。
    if (const auto* Global = ULxGameInstanceSubsystem::GetInstance(World))
        if (auto* Clock = Global->GetWorldInfoManager(); Clock && Clock->GetWorld() == World)
            Clock->Tick(DeltaTime);
    const double Now = GetWorld()->GetTimeSeconds();
    // 绝对时间推导片号，长帧只分发一次；恢复和持续效果各自按实际时间补算。
    constexpr int64 RecoverySlices = int64(LxResourceTimeSliceSeconds / Slice + 0.50);
    constexpr int64 EffectSlices = int64(BUFF_COMPONENT_TIMER_INTERVAL / Slice + 0.50);
    static_assert(RecoverySlices > 0 && EffectSlices > 0);
    const int64 Previous = SliceIndex;
    SliceIndex = FMath::FloorToInt64((Now + 0.000001) / Slice);
    if (SliceIndex > Previous)
    {
        if (SliceIndex / EffectSlices != Previous / EffectSlices) Dispatch(ELxPulse::Effects);
        if (SliceIndex / RecoverySlices != Previous / RecoverySlices) Dispatch(ELxPulse::Recovery);
        if (World->GetNetMode() != NM_Client) Dispatch(ELxPulse::IndependentAI);
        if (World->GetNetMode() != NM_Client && SliceIndex / 2 != Previous / 2)
        {
            TArray<const APawn*, TInlineAllocator<4>> Pawns;
            TArray<FVector, TInlineAllocator<4>> Sources;
            CollectPlayers(Pawns);
            for (const APawn* P : Pawns) Sources.Add(P->GetActorLocation());
            for (auto It = ExtraSources.CreateIterator(); It; ++It)
            {
                AActor* Source = It->Get();
                if (!Source || Source->GetWorld() != World || !Source->HasActorBegunPlay()) It.RemoveCurrent();
                else Sources.Add(Source->GetActorLocation());
            }
            Grid.Refresh(Sources, Now);
        }
    }
    if (Now >= NextCleanup)
    {
        NextCleanup = Now + 10.00;
        Grid.Prune();
        for (auto It = Jobs.CreateIterator(); It; ++It)
            if (!It.Value().Owner.IsValid() || !It.Value().Action.IsBound()) It.RemoveCurrent();
        for (auto& Lane : Queues)
        {
            const int32 Removed = Lane.RemoveAll([this](const FTicket& T) { return !Current(T); });
            if (Removed) Lane.Heapify();
        }
    }

    // 关键任务不受普通预算限制；同帧递归投递留到下一帧，避免回调循环。
    const uint64 Cutoff = Serial;
    const double Due = Now + UE_DOUBLE_SMALL_NUMBER;
    while (!Queues[0].IsEmpty() && Queues[0].HeapTop().Due <= Due && Queues[0].HeapTop().Id <= Cutoff)
        Execute(0, Now);

    LastFrameJobs = 0;
    const double Begin = FPlatformTime::Seconds();
    const double Stop = Begin + FMath::Max(0.00f, LxSchedule::Budget.GetValueOnGameThread()) / 1000.00;
    const int32 MaxJobs = FMath::Max(1, LxSchedule::Limit.GetValueOnGameThread());
    const uint64 Ready = Serial;
    for (int32 I = 0; LastFrameJobs < MaxJobs && (I == 0 || FPlatformTime::Seconds() < Stop); ++I)
    {
        int32 Best = INDEX_NONE;
        double First = TNumericLimits<double>::Max();
        for (int32 Lane = 1; Lane < 4; ++Lane)
        {
            if (Queues[Lane].IsEmpty()) continue;
            const FTicket& Head = Queues[Lane].HeapTop();
            if (Head.Due > Due || Head.Id > Ready) continue;
            // 更早到期的任务会逐步超过新任务，避免后台队列饥饿。
            const double Deadline = Head.Due + (Lane == 1 ? 0.00 : Lane == 2 ? 0.20 : 1.00);
            if (Deadline < First) { First = Deadline; Best = Lane; }
        }
        if (Best == INDEX_NONE) break;
        if (Execute(Best, Now)) ++LastFrameJobs;
    }
    LastQueueMs = (FPlatformTime::Seconds() - Begin) * 1000.00;
}

void ULxWorldScheduler::SetHotspotSource(AActor* Source, bool bEnabled)
{
    if (!IsValid(Source) || Source->GetWorld() != GetWorld() || GetWorld()->GetNetMode() == NM_Client) return;
    if (bEnabled) ExtraSources.Add(Source);
    else ExtraSources.Remove(Source);
}

void ULxWorldScheduler::CollectPlayers(TArray<const APawn*,TInlineAllocator<4>>& Out)
{
    if (SampleTime != GetWorld()->GetTimeSeconds())
    {
        SampleTime = GetWorld()->GetTimeSeconds();
        Players.Reset();
        for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            APawn* P = It->IsValid() ? It->Get()->GetPawn() : nullptr;
            if (IsValid(P) && !P->IsA<ASpectatorPawn>()) Players.Add(P);
        }
    }
    for (auto P : Players) if (P.IsValid()) Out.Add(P.Get());
}

void ULxWorldScheduler::Subscribe(ELxPulse Pulse, UObject* Owner, FSimpleDelegate Action)
{
    if (!Owner || !IsInitialized() || Pulse >= ELxPulse::Count) return;
    auto& Group = Subscribers[int32(Pulse)];
    if (Action.IsBound() && IsValid(Owner)) Group.Add(Owner, MoveTemp(Action));
    else Group.Remove(Owner);
}

bool ULxWorldScheduler::Subscribed(ELxPulse Pulse, const UObject* Owner) const
{
    return Pulse < ELxPulse::Count && Subscribers[int32(Pulse)].Contains(Owner);
}

void ULxWorldScheduler::Dispatch(ELxPulse Pulse)
{
    auto& Group = Subscribers[int32(Pulse)];
    if (Group.IsEmpty()) return;
    // 业务可能注销自身或使另一角色死亡，不使用跨回调的映射迭代器。
    TArray<TWeakObjectPtr<UObject>> Batch;
    Group.GenerateKeyArray(Batch);
    for (auto Owner : Batch)
    {
        const auto* Callback = Group.Find(Owner);
        if (!Owner.IsValid() || !Callback || !Callback->IsBound()) { Group.Remove(Owner); continue; }
        FSimpleDelegate Call = *Callback;
        Call.ExecuteIfBound();
    }
}

TStatId ULxWorldScheduler::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(ULxWorldScheduler, STATGROUP_Tickables);
}

void ULxWorldScheduler::Deinitialize()
{
    Jobs.Reset();
    for (auto& Lane : Queues) Lane.Reset();
    Players.Reset();
    ExtraSources.Reset();
    Grid = FLxHotspotGrid();
    for (auto& Group : Subscribers) Group.Reset();
    Super::Deinitialize();
}
