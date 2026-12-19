#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"
#include "LxSource/Model/Quest/DataType/LxQuestSeriesAsset.h"
#include "LxSource/Player/Characters/LxAICharacter.h"

/** 使用正式怪物角色默认值核对同类累计、具体种类筛选以及界面计数。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxQuestTargetsTest, "BraveContinent.Quest.Targets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 读取现有角色资产与项目标签，所有任务配置仅存在于测试内存中。 */
bool FLxQuestTargetsTest::RunTest(const FString& Parameters)
{
	const auto Demon = FGameplayTag::RequestGameplayTag(TEXT("角色.怪物.魔物"));
	const auto Eye = FGameplayTag::RequestGameplayTag(TEXT("角色.怪物.魔物.眼魔"));
	FLxQuestNodeDefinition Goal;
	Goal.Goal = ELxQuestGoal::MonsterKill;
	Goal.GoalCount = 4;
	int32 Count = 0;
	for (const FString Name : {FString(TEXT("眼魔")), FString(TEXT("史莱姆"))})
	{
		const FString Path = FString::Printf(TEXT("/Game/项目内容/功能资产/角色资产/怪物角色资产/%s/%s角色.%s角色_C"), *Name, *Name, *Name);
		const UClass* Type = LoadClass<ALxAICharacter>(nullptr, *Path);
		if (!TestNotNull(*Name, Type)) return false;
		const auto Kind = Type->GetDefaultObject<ALxAICharacter>()->GetQuestMonsterKind();
		Goal.GoalMonsters = {Demon, Eye};
		if (Goal.MatchesMonster(Kind)) ++Count;
		Goal.GoalMonsters = {Eye};
		TestEqual(TEXT("指定眼魔时只统计眼魔"), Goal.MatchesMonster(Kind), Name == TEXT("眼魔"));
	}
	Goal.GoalMonsters = {Demon};
	TestEqual(TEXT("两种怪物各贡献一次"), Count, 2);
	TestEqual(TEXT("击杀进度文案"), Goal.FormatGoalProgress(Count).ToString(), FString(TEXT("击杀魔物 2/4")));

	const auto Fish = FGameplayTag::RequestGameplayTag(TEXT("物品.分类.鱼类"));
	Goal.Goal = ELxQuestGoal::Deliver;
	Goal.GoalItems = {Fish};
	TestEqual(TEXT("交付进度文案"), Goal.FormatGoalProgress(1).ToString(), FString(TEXT("交付鱼类 1/4")));
	Goal.GoalItems = {LxTag_Item_Material};
	TestTrue(TEXT("物品父标签接受具体材料"), Goal.MatchesItem(LxTag_Item_Material_Currency_Gold));
	Goal.GoalItems = {LxTag_Item_Material_ChestKey};
	TestTrue(TEXT("具体物品匹配自身"), Goal.MatchesItem(LxTag_Item_Material_ChestKey));
	TestFalse(TEXT("其他材料不能代替指定物品"), Goal.MatchesItem(LxTag_Item_Material_Currency_Gold));

	// 真实的一格背包验证扣物与发奖的事务边界，角色只存在于临时世界。
	auto* Tables = LxCharacterRace::GetConfiguredManager();
	if (!TestNotNull(TEXT("物品数据入口"), Tables)) return false;
	const_cast<ULxGameDataTablesManager*>(Tables)->LoadDataTables();
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	World->InitializeActorsForPlay(FURL());
	auto* Player = World->SpawnActor<ALxBaseCharacter>();
	if (!TestNotNull(TEXT("临时角色"), Player)) return false;
	Player->InitialCharacterInformation();
	auto* Bag = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const TArray<FLxItemQuote> Payment = {FLxItemQuote(LxTag_Item_Material_Currency_Gold, 3)};
	const TArray<FLxItemQuote> Reward = {FLxItemQuote(LxTag_Item_Material_ChestKey, 1)};
	if (!TestTrue(TEXT("准备一格满背包"), Bag && Bag->RestoreBackpackSaveData(1, {}) && Bag->AddItemList(Payment))) return false;
	Goal.GoalItems = {LxTag_Item_Material};
	const auto Match = [&Goal](FGameplayTag Item) { return Goal.MatchesItem(Item); };
	TestFalse(TEXT("物品不足不能提交"), LxSafeItemOperations::ExchangeBackpackRewards(Player, Bag, Reward, 4, Match));
	TestFalse(TEXT("奖励无空间不能提交"), LxSafeItemOperations::ExchangeBackpackRewards(Player, Bag, Reward, 2, Match));
	TestTrue(TEXT("失败保留原物品"), Bag->CheckHaveItemList(Payment));
	TestTrue(TEXT("整批交付腾出奖励槽"), LxSafeItemOperations::ExchangeBackpackRewards(Player, Bag, Reward, 3, Match));
	TestTrue(TEXT("奖励到账且材料扣清"), Bag->CheckHaveItemList(Reward) && Bag->GetGoldCount() == 0);
	return true;
}
#endif
