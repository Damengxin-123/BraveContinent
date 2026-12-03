#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/World/AISpawn/LxAISpawnPointActor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 验证共享每帧额度、逐只恢复存档，以及场景标记受遮挡时取消待生成任务。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBCAISpawnQueueTest, "BraveContinent.AISpawn.GradualPopulation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 在独立世界中检查正常补怪和存档恢复的实际活怪数量。 */
bool FBCAISpawnQueueTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();

	/** 创建无导航依赖的测试点，固定补到两只。 */
	const auto CreateSpawnPoint = [World](const FVector& Location, bool bManaged = false)
	{
		const FTransform Transform(Location);
		ALxAISpawnPointActor* Point = World->SpawnActorDeferred<ALxAISpawnPointActor>(ALxAISpawnPointActor::StaticClass(), Transform);
		Point->bSpawnOnNavigation = false;
		Point->BaseMonsterCount = 2;
		// 采用默认旧版波动值，仍应一次排入全部缺额。
		Point->bManagedBySceneSpawner = bManaged;
		Point->MonsterTypes.AddDefaulted_GetRef().NormalCharacterClass = ALxAICharacter::StaticClass();
		Point->FinishSpawning(Transform);
		return Point;
	};
	ALxAISpawnPointActor* First = CreateSpawnPoint(FVector::ZeroVector);
	ALxAISpawnPointActor* Second = CreateSpawnPoint(FVector(3000.0, 0.0, 0.0));
	TestEqual(TEXT("普通刷怪点默认每十分钟检查"), First->CheckIntervalSeconds, 600.00f);
	First->CheckPopulation();
	TestEqual(TEXT("刷怪点启动时不集中创建"), First->GetCurrentMonsterCount() + Second->GetCurrentMonsterCount(), 0);
	for (int32 Step = 1; Step <= 4; ++Step)
	{
		World->Tick(LEVELTICK_All, 0.02f);
		TestEqual(TEXT("两个点每次世界更新合计增加一只"), First->GetCurrentMonsterCount() + Second->GetCurrentMonsterCount(), Step);
		if (Step == 2) TestEqual(TEXT("两个点轮流获得生成机会"), Second->GetCurrentMonsterCount(), 1);
	}

	FLxAISpawnPointSaveRecord Record;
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

	ALxAISpawnPointActor* Managed = CreateSpawnPoint(FVector(6000.00, 0.00, 0.00), true);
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
	Managed->GetLivingMonsters()[0]->Destroy();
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
	return true;
}

#endif
