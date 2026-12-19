#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/World/AISpawn/LxAISpawnPointActor.h"
#include "LxARPG/LxSource/World/Spawn/LxActorSpawnQueueSubsystem.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxAISpawnPointSaveComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"
#include "NativeGameplayTags.h"
#include "UObject/StrongObjectPtr.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

namespace
{
	/** 两个固定点和一个场景托管点分别登记，测试标识只在开发自动化构建中存在。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TestSpawnFirst, "AI.刷怪点.自动化测试.普通甲");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TestSpawnSecond, "AI.刷怪点.自动化测试.普通乙");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TestSpawnManaged, "AI.刷怪点.自动化测试.场景托管");
}

/** 验证共享每帧额度、逐只恢复存档，以及场景标记受遮挡时取消待生成任务。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBCAISpawnQueueTest, "BraveContinent.AISpawn.GradualPopulation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 在独立世界中检查正常补怪和存档恢复的实际活怪数量。 */
bool FBCAISpawnQueueTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	{
		// 离线配置也只允许读取本次临时槽，初始化结束即恢复原设置。
		TGuardValue<FString> TestSlot(GetMutableDefault<ULxGameSettings>()->SaveSlotName,
			TEXT("SpawnQueueTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
		Instance->InitializeStandalone();
	}
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		if (World->HasBegunPlay()) World->EndPlay(EEndPlayReason::Quit);
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	auto* Global = Instance->GetSubsystem<ULxGameInstanceSubsystem>();
	if (!TestNotNull(TEXT("测试世界已创建游戏实例子系统"), Global)) return false;
	// 使用真实的注册和快照逻辑，持久化回调只接收内存数据。
	auto* Saves = NewObject<ULxSaveManager>(Global);
	if (!TestTrue(TEXT("创建独立刷怪存档"), Saves->InitializeSession(NewObject<ULxGameSaveData>(Saves),
		FLxPersistSaveSession::CreateLambda([](const ULxGameSaveData*) { return true; })))) return false;
	Global->SetSessionSaveManager(Saves);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	if (!World->HasBegunPlay()) World->GetWorldSettings()->NotifyBeginPlay();

	/** 创建无导航依赖的测试点，固定补到两只。 */
	const auto CreateSpawnPoint = [World](FGameplayTag Id, const FVector& LocationMeters, bool bManaged = false)
	{
		const FTransform Transform(LocationMeters * 100.00);
		ALxAISpawnPointActor* Point = World->SpawnActorDeferred<ALxAISpawnPointActor>(ALxAISpawnPointActor::StaticClass(), Transform);
		if (!Point) return Point;
		Point->SpawnPointId = Id;
		Point->bSpawnOnNavigation = false;
		Point->BaseMonsterCount = 2;
		// 采用默认旧版波动值，仍应一次排入全部缺额。
		Point->bManagedBySceneSpawner = bManaged;
		Point->MonsterTypes.AddDefaulted_GetRef().NormalCharacterClass = ALxAICharacter::StaticClass();
		Point->FinishSpawning(Transform);
		return Point;
	};
	ALxAISpawnPointActor* First = CreateSpawnPoint(TestSpawnFirst, FVector::ZeroVector);
	ALxAISpawnPointActor* Second = CreateSpawnPoint(TestSpawnSecond, FVector(30.00, 0.00, 0.00));
	if (!TestTrue(TEXT("两个普通刷怪点创建成功"), First && Second)) return false;
	TestEqual(TEXT("普通刷怪点默认每十分钟检查"), First->CheckIntervalSeconds, 600.00f);
	First->CheckPopulation();
	TestEqual(TEXT("刷怪点启动时不集中创建"), First->GetCurrentMonsterCount() + Second->GetCurrentMonsterCount(), 0);
	for (int32 Step = 1; Step <= 4; ++Step)
	{
		World->Tick(LEVELTICK_All, 0.02f);
		TestEqual(TEXT("两个点每次世界更新合计增加一只"), First->GetCurrentMonsterCount() + Second->GetCurrentMonsterCount(), Step);
		if (Step == 2) TestEqual(TEXT("两个点轮流获得生成机会"), Second->GetCurrentMonsterCount(), 1);
	}

	// 不同业务提交的创建工作应占用同一份逐帧额度。
	auto* Queue = World->GetSubsystem<ULxActorSpawnQueueSubsystem>();
	if (!TestNotNull(TEXT("世界提供公共创建队列"), Queue)) return false;
	TArray<int32> Order;
	for (int32 Index : {1, 2})
	{
		Queue->Enqueue([&Order, Index](UWorld& InWorld)
		{
			if (InWorld.SpawnActor<AActor>()) Order.Add(Index);
		});
	}
	TestEqual(TEXT("提交时不立即创建"), Order.Num(), 0);
	for (int32 Step = 1; Step <= 2; ++Step)
	{
		World->Tick(LEVELTICK_All, 0.02f);
		if (TestEqual(TEXT("每帧只完成一个通用创建请求"), Order.Num(), Step))
			TestEqual(TEXT("创建请求保持进入顺序"), Order.Last(), Step);
	}
	TestFalse(TEXT("没有工作时停止调度"), Queue->IsTickable());

	FLxAISpawnPointSaveRecord Record;
	Record.SaveID = First->GetSpawnPointId();
	FLxAISpawnPopulationEntry& Saved = Record.Population.AddDefaulted_GetRef();
	Saved.CharacterClass = TSoftClassPtr<ALxAICharacter>(ALxAICharacter::StaticClass());
	Saved.Count = 3;
	TestTrue(TEXT("接受存档恢复"), First->RestorePopulation(Record));
	for (int32 Step = 1; Step <= 3; ++Step)
	{
		World->Tick(LEVELTICK_All, 0.02f);
		TestEqual(TEXT("存档怪物逐只生成"), First->GetCurrentMonsterCount(), Step);
		FLxAISpawnPointSaveRecord Captured;
		if (TestTrue(TEXT("恢复中可以采集完整组成"), First->CapturePopulation(Captured)))
		{
			int32 CapturedCount = 0;
			for (const FLxAISpawnPopulationEntry& Entry : Captured.Population) CapturedCount += Entry.Count;
			TestEqual(TEXT("待生成数量完整计入存档"), CapturedCount, 3);
		}
	}

	ALxAISpawnPointActor* Managed = CreateSpawnPoint(TestSpawnManaged, FVector(60.00, 0.00, 0.00), true);
	if (!TestNotNull(TEXT("场景托管点创建成功"), Managed)) return false;
	World->Tick(LEVELTICK_All, 0.02f);
	TestEqual(TEXT("场景标记默认等待调度"), Managed->GetCurrentMonsterCount(), 0);
	Managed->UpdateSceneSpawnPermission(true);
	World->Tick(LEVELTICK_All, 0.02f);
	TestEqual(TEXT("通视标记逐帧创建"), Managed->GetCurrentMonsterCount(), 1);
	Managed->UpdateSceneSpawnPermission(false);
	World->Tick(LEVELTICK_All, 0.02f);
	TestEqual(TEXT("遮挡后取消待生成角色"), Managed->GetCurrentMonsterCount(), 1);
	Managed->UpdateSceneSpawnPermission(true);
	World->Tick(LEVELTICK_All, 0.02f);
	TestEqual(TEXT("恢复通视只补足缺少的角色"), Managed->GetCurrentMonsterCount(), 2);
	const double RefillStart = World->GetTimeSeconds();
	const auto Living = Managed->GetLivingMonsters();
	if (!TestTrue(TEXT("托管点存在可移除的怪物"), !Living.IsEmpty() && IsValid(Living[0]))) return false;
	Living[0]->Destroy();
	Managed->UpdateSceneSpawnPermission(false);
	Managed->UpdateSceneSpawnPermission(true);
	World->Tick(LEVELTICK_All, 0.02f);
	TestEqual(TEXT("未到检查时间，重新通视也不提前补怪"), Managed->GetCurrentMonsterCount(), 1);
	// 推进独立测试世界的游戏时间，验证点位自身的到期调度。
	for (int32 Step = 0; Step < 5990; ++Step) World->Tick(LEVELTICK_TimeOnly, 0.10f);
	Managed->UpdateSceneSpawnPermission(true);
	World->Tick(LEVELTICK_All, 0.02f);
	TestEqual(TEXT("十分钟截止前不入队"), Managed->GetCurrentMonsterCount(), 1);
	for (int32 Step = 0; Step < 12; ++Step) World->Tick(LEVELTICK_TimeOnly, 0.10f);
	TestTrue(TEXT("游戏时钟已越过六百秒"), World->GetTimeSeconds() >= RefillStart + 600.00);
	Managed->UpdateSceneSpawnPermission(true);
	World->Tick(LEVELTICK_All, 0.02f);
	TestEqual(TEXT("数量检查补齐恰好一只的缺额"), Managed->GetCurrentMonsterCount(), 2);
	for (auto* Point : {First, Second, Managed})
	{
		if (!TestTrue(TEXT("按独立标签采集临时刷怪点"), Point->SaveComponent->CacheSaveData())) return false;
		TestTrue(TEXT("快照包含对应刷怪点"), Saves->GetSaveData()->SpawnPoints.Contains(Point->GetSpawnPointId()));
	}
	TestEqual(TEXT("三个刷怪点的记录互不覆盖"), Saves->GetSaveData()->SpawnPoints.Num(), 3);
	return true;
}

#endif
