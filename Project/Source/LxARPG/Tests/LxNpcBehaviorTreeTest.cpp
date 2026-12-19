#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/LxSource/Model/AI/Logic/LxAIBehaviorTreeExecutor.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LxSource/World/AISpawn/LxAISpawnPointActor.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxSource/Model/AI/Logic/LxInstantCombatRuntime.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Controllers/LxAIController.h"

/** 测试真实控制器切树、交互打断及效果伤害入口。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxNpcBehaviorTreeTest, "BraveContinent.AI.NpcBehaviorSwitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 每次编辑器帧推进临时世界一次，避免同一帧重复执行定时器。 */
DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FLxNpcBehaviorVerification, TFunction<bool()>, VerifyNextFrame);

bool FLxNpcBehaviorVerification::Update()
{
	return VerifyNextFrame();
}

bool FLxNpcBehaviorTreeTest::RunTest(const FString& Parameters)
{
	const auto Settings = UWorld::InitializationValues().CreatePhysicsScene(false).ShouldSimulatePhysics(false)
		.CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	/** 完成测试后清理临时世界及其引擎上下文。 */
	const auto CleanWorld = [World]()
	{
		World->EndPlay(EEndPlayReason::Quit);
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	bool bRunningLatentVerification = false;
	ON_SCOPE_EXIT { if (!bRunningLatentVerification) CleanWorld(); };
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	auto* Npc = World->SpawnActor<ALxAICharacter>();
	auto* Visitor = World->SpawnActor<AActor>(FVector(0.00, 100.00, 0.00), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("NPC角色"), Npc) || !TestNotNull(TEXT("交互者"), Visitor)) return false;
	Npc->SpawnDefaultController();
	auto* AI = Cast<ALxAIController>(Npc->GetController());
	if (!TestNotNull(TEXT("NPC控制器"), AI)) return false;
	auto* Interaction = NewObject<ULxInteractableComponent>(Npc);
	Npc->AddInstanceComponent(Interaction);
	Interaction->RegisterComponent();
	auto* NpcTree = NewObject<ULxNpcBehaviorTree>(Npc);
	TestTrue(TEXT("切换到NPC树"), Npc->SetCharacterBehaviorTree(NpcTree));
	auto* NpcRuntime = AI->GetInstantCombatRuntime();
	if (!TestNotNull(TEXT("NPC树独立实例"), NpcRuntime)) return false;
	/** 依次验证初始循环、交互接管、会话释放及运行时换树。 */
	TFunction<bool()> VerifyNextFrame = [this, World, Npc, AI, Interaction, Visitor, NpcTree, NpcRuntime, CleanWorld,
		Frames = 0, Stage = 0]() mutable
	{
		World->Tick(LEVELTICK_All, 0.10f);
		if (++Frames < 5) return false;
		Frames = 0;
		if (Stage == 0)
		{
			TestEqual(TEXT("初始无敌判定后进入待机"), NpcRuntime->GetInstructionNode(), FName(TEXT("待机")));
			Interaction->BeginNpcFacing(Visitor);
			++Stage;
			return false;
		}
		if (Stage == 1)
		{
			TestTrue(TEXT("交互打断当前循环"), NpcRuntime->IsInterrupting());
			TestEqual(TEXT("交互期间执行交互指令"), NpcRuntime->GetCommand(), ELxInstantCommand::Interact);
			Interaction->EndNpcFacing(Visitor);
			++Stage;
			return false;
		}
		TestEqual(TEXT("结束交互后恢复默认循环"), NpcRuntime->GetInstructionNode(), FName(TEXT("待机")));
		FLxEffectPackage Hit;
		Hit.TargetActor = Npc;
		Hit.SourceContext.SourceActor = Visitor;
		auto& Damage = Hit.DamageEffects.AddDefaulted_GetRef();
		Damage.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
		Damage.DamageValue = 10.00f;
		FLxDamageReceiveResult Result;
		Npc->FindComponentByClass<ULxCharacterDataTransactionComponent>()->ReceiveIncomingEffectPackage(Hit, Result, true);
		TestTrue(TEXT("正式伤害入口忽略免伤NPC"), Result.bIgnoredDamage && Result.GetTotalDamageValue() == 0.00f);
		auto* CombatTree = LoadObject<ULxInstantCombatTree>(nullptr,
			TEXT("/Game/项目内容/功能资产/角色资产/怪物角色资产/城外怪物即时战斗.城外怪物即时战斗"));
		if (TestNotNull(TEXT("已有即时战斗树"), CombatTree))
		{
			TestTrue(TEXT("运行时切换到已有即时战斗树"), Npc->SetCharacterBehaviorTree(CombatTree));
			TestFalse(TEXT("离开NPC树后解除整树免伤"), Npc->IsInvulnerable());
			TestTrue(TEXT("旧实例已释放指令，新树拥有独立实例"),
				!NpcRuntime->GetInstructionId().IsValid() && AI->GetInstantCombatRuntime() != NpcRuntime);
			// 临时营地不启动生成或存档，只观测控制权变更和暂停、恢复。
			const FTransform Pose(FVector::ZeroVector);
			auto* Point = World->SpawnActorDeferred<ALxAISpawnPointActor>(ALxAISpawnPointActor::StaticClass(), Pose);
			if (TestNotNull(TEXT("临时营地"), Point))
			{
				auto* Scheduler = World->GetSubsystem<ULxWorldScheduler>();
				Npc->SetSpawnPoint(Point);
				TestTrue(TEXT("交给营地后退出独立角色批次"), Point->GetDecisionMemberCount() == 1 &&
					!Scheduler->Subscribed(ELxPulse::IndependentAI, AI));
				AI->SetSceneBehaviorPaused(true);
				TestEqual(TEXT("暂停最后一位时停止营地分发"), Point->GetDecisionMemberCount(), 0);
				AI->SetSceneBehaviorPaused(false);
				TestEqual(TEXT("唤醒时恢复原有战斗周期"), Point->GetDecisionPeriod(), 0.10);
				Npc->SetSpawnPoint(nullptr);
				TestTrue(TEXT("离开营地后恢复独立批次"), Point->GetDecisionMemberCount() == 0 &&
					Scheduler->Subscribed(ELxPulse::IndependentAI, AI));
				Point->Destroy();
			}
			TestTrue(TEXT("切回NPC树后恢复免伤"), Npc->SetCharacterBehaviorTree(NpcTree) && Npc->IsInvulnerable());
		}
		auto* Dialogue = LoadObject<ULxInteractionTreeAsset>(nullptr,
			TEXT("/Game/项目内容/功能资产/角色资产/简单交互单位资产/海港居民/交互配置/红裙村女对话.红裙村女对话"));
		if (TestNotNull(TEXT("已有对话树"), Dialogue))
		{
			TestTrue(TEXT("角色可在运行中装载对话树"), Npc->SetCharacterInteractionTree(Dialogue));
			TestTrue(TEXT("角色可卸载对话树"), Npc->SetCharacterInteractionTree(nullptr));
			TestEqual(TEXT("卸载后无旧交互入口"), Interaction->GetRootInteractionNodes().Num(), 0);
		}
		// 未配置死亡阶段也必须退出延迟死亡，不能让 AI 留在待机循环。
		auto* Executor = NewObject<ULxAIBehaviorTreeExecutor>(Npc);
		Executor->Initialize(Npc);
		auto* Transaction = Npc->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		TestTrue(TEXT("死亡分支前角色存活"), Transaction->IsCharacterAlive());
		Transaction->SetDeferDeathForAI(true);
		FLxAIAnalysisDecision Death;
		Death.bHasBranch = true;
		Death.Entry = ELxAIBehaviorEntry::CharacterDeath;
		Executor->TickExecution(NewObject<ULxAIBehaviorTreeAsset>(), Death, nullptr, FVector::ZeroVector, 0.01f);
		TestFalse(TEXT("缺少死亡阶段时正常结束生命周期"), Transaction->IsCharacterAlive());
		CleanWorld();
		return true;
	};
	ADD_LATENT_AUTOMATION_COMMAND(FLxNpcBehaviorVerification(MoveTemp(VerifyNextFrame)));
	bRunningLatentVerification = true;
	return true;
}
#endif
