#if WITH_DEV_AUTOMATION_TESTS
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 用独立世界验证基础片、超时合并、回调重入、跨帧预算及多人热点。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxWorldSchedulerTest, "BraveContinent.Time.WorldScheduler",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxWorldSchedulerTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("临时世界"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    auto* Queue = World->GetSubsystem<ULxWorldScheduler>();
    if (!TestNotNull(TEXT("世界调度器"), Queue)) return false;
    IConsoleVariable* Limit = IConsoleManager::Get().FindConsoleVariable(TEXT("lx.Schedule.MaxJobs"));
    if (!TestNotNull(TEXT("队列预算"), Limit)) return false;
    const int32 OldLimit = Limit->GetInt();
    Limit->Set(1, ECVF_SetByCode);
    ON_SCOPE_EXIT { Limit->Set(OldLimit, ECVF_SetByCode); };

    // 推进独立世界时间，不依赖实际帧率。
    auto Step = [World, Queue](double Seconds)
    {
        World->TimeSeconds += Seconds;
        Queue->Tick(static_cast<float>(Seconds));
    };
    int32 Effects = 0, Recovery = 0;
    Queue->Subscribe(ELxPulse::Effects, World, FSimpleDelegate::CreateLambda([&] { ++Effects; }));
    Queue->Subscribe(ELxPulse::Recovery, World, FSimpleDelegate::CreateLambda([&]
    {
        ++Recovery;
        Queue->Subscribe(ELxPulse::Recovery, World);
    }));
    Step(0.09);
    TestEqual(TEXT("未到首片不分发"), Effects, 0);
    Step(0.01);
    TestTrue(TEXT("高频片与恢复片分开"), Effects == 1 && Recovery == 0);
    Step(0.35);
    TestTrue(TEXT("长帧合并，保留不足一片的时间"), Effects == 2 && Recovery == 1 && Queue->GetSliceIndex() == 4);
    Step(0.05);
    TestTrue(TEXT("恢复回调可注销自身"), Effects == 3 && Recovery == 1);
    Queue->Subscribe(ELxPulse::Effects, World);

    FString Order;
    Queue->Enqueue(World, FSimpleDelegate::CreateLambda([&] { Order += TEXT("乙"); }), ELxWork::Background);
    Queue->Enqueue(World, FSimpleDelegate::CreateLambda([&] { Order += TEXT("甲"); }), ELxWork::Gameplay);
    Queue->Enqueue(World, FSimpleDelegate::CreateLambda([&] { Order += TEXT("先"); }), ELxWork::Critical);
    Step(0.01);
    TestEqual(TEXT("关键任务不被普通预算阻塞"), Order, FString(TEXT("先甲")));
    TestEqual(TEXT("待下一帧处理"), Queue->PendingCount(), 1);
    Step(0.01);
    TestEqual(TEXT("低频任务跨帧继续"), Order, FString(TEXT("先甲乙")));

    int32 Executed = 0;
    uint64 Job = 0;
    Job = Queue->Add(World, FSimpleDelegate::CreateLambda([&]
    {
        if (++Executed == 1) Queue->Change(Job, 0.00);
        else Queue->Cancel(Job);
    }), 0.10, ELxWork::Gameplay);
    Step(1.00);
    Step(1.00);
    TestEqual(TEXT("积压只执行一次且支持回调内暂停"), Executed, 1);
    Queue->Change(Job, 0.50);
    Step(0.49);
    TestEqual(TEXT("恢复后等待新周期"), Executed, 1);
    Step(0.01);
    TestTrue(TEXT("恢复后可在回调内取消"), Executed == 2 && !Queue->Contains(Job));
    UObject* Temporary = NewObject<USceneComponent>();
    Queue->Add(Temporary, FSimpleDelegate::CreateLambda([&] { ++Executed; }), 0.10, ELxWork::Scene, false);
    Temporary->MarkAsGarbage();
    Step(0.20);
    TestEqual(TEXT("失效对象不再执行"), Executed, 2);

    FLxHotspotGrid Grid;
    ELxHeat Heat = ELxHeat::Near;
    const FVector Center(-120000.00, -80000.00, 0.00);
    const uint64 Watch = Grid.Watch(World, Center, 10.00, FLxHeatChanged::CreateLambda([&](ELxHeat NewHeat) { Heat = NewHeat; }));
    TArray<FVector> Sources { FVector::ZeroVector, Center };
    Grid.Refresh(Sources, 0.00);
    Sources.Pop();
    Grid.Refresh(Sources, 0.20);
    Grid.Refresh(Sources, 3.00);
    TestTrue(TEXT("降级缓冲内保持原等级"), Heat == ELxHeat::Near);
    Grid.Refresh(Sources, 3.20);
    TestTrue(TEXT("最后一位附近玩家离开后休眠"), Heat == ELxHeat::Sleeping);
    Sources.Add(Center + FVector(11000.00, 0.00, 0.00));
    Grid.Refresh(Sources, 3.40);
    TestTrue(TEXT("传送到负坐标区域直接唤醒"), Heat == ELxHeat::Normal);
    Sources.Last() = Center;
    Grid.Refresh(Sources, 3.60);
    TestTrue(TEXT("采用最近玩家等级"), Heat == ELxHeat::Near);
    Grid.Forget(Watch);
    Grid.Refresh({}, 4.00);
    Grid.Refresh({}, 8.00);
    TestTrue(TEXT("注销后不再发出事件"), Heat == ELxHeat::Near);
    return true;
}
#endif
