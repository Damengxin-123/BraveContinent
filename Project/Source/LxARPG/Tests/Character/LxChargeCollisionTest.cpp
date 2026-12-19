#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSpawnEntitySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillDetectionComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Visual/LxSkillVisualComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 从正式蓝图创建充能表现和火球，检查表现与命中检测各自的职责。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxChargeCollisionTest, "BraveContinent.Skill.ChargeCollision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 验证充能进度可以独立刷新，真正发射的火球仍绑定球形碰撞体。 */
bool FLxChargeCollisionTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("创建技能测试世界"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		if (World->HasBegunPlay()) World->EndPlay(EEndPlayReason::Quit);
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	if (!World->HasBegunPlay()) World->GetWorldSettings()->NotifyBeginPlay();

	/** 复用技能工厂的延迟生成顺序，让蓝图先完成构造和碰撞来源采集。 */
	const auto SpawnUnit = [World](const TCHAR* Folder, const TCHAR* Name) -> ALxSkillUnitActor*
	{
		const FString Path = FString::Printf(TEXT("/Game/项目内容/功能资产/技能资产/技能单元实体/%s/%s.%s_C"), Folder, Name, Name);
		auto* Class = LoadClass<ALxSkillUnitActor>(nullptr, *Path);
		if (!Class) return nullptr;
		auto* Unit = World->SpawnActorDeferred<ALxSkillUnitActor>(Class, FTransform::Identity,
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Unit) return nullptr;
		Unit->SetAutoActivateSkillUnit(false);
		Unit->FinishSpawning(FTransform::Identity);
		return Unit;
	};

	for (const TCHAR* Name : {TEXT("火焰充能"), TEXT("冰霜充能"), TEXT("奥术充能"), TEXT("咒术充能")})
	{
		auto* Preview = Cast<ALxSpawnEntitySkillUnitActor>(SpawnUnit(TEXT("充能表现"), Name));
		if (!TestNotNull(Name, Preview)) return false;
		auto* Visual = Preview->FindComponentByClass<ULxSkillVisualComponent>();
		if (!TestNotNull(TEXT("保留充能特效组件"), Visual)) return false;
		Visual->SetManaChargeProgress(0.50f);
		TestEqual(TEXT("特效收到半充能进度"), Visual->GetManaChargeProgress(), 0.50f);
		TestTrue(TEXT("纯表现单元不注册命中体"), Preview->GetSkillUnitOverlapEventSources().IsEmpty());
	}

	auto* Projectile = SpawnUnit(TEXT("投射物"), TEXT("火球术_01"));
	if (!TestNotNull(TEXT("火球弹体"), Projectile)) return false;
	auto* Sphere = Projectile->FindComponentByClass<USphereComponent>();
	auto* Detection = Projectile->GetSkillDetectionComponent();
	if (!TestTrue(TEXT("实际弹体保留可查询的球形检测来源"), Sphere && Detection && Sphere->IsQueryCollisionEnabled()
		&& Sphere->GetGenerateOverlapEvents() && Projectile->GetSkillUnitOverlapEventSources().Contains(Sphere))) return false;
	/** 检查真实检测组件的绑定，避免误将其他监听者当作命中检测。 */
	const auto IsListening = [Sphere, Detection]()
	{
		const auto Listeners = Sphere->OnComponentBeginOverlap.GetShared();
		return Listeners && Listeners->GetAllObjects().Contains(Detection);
	};
	Detection->StartDetection();
	TestTrue(TEXT("弹体能接收重叠事件"), IsListening());
	Detection->StopDetection();
	TestFalse(TEXT("停止后解绑重叠事件"), IsListening());
	return true;
}
#endif
