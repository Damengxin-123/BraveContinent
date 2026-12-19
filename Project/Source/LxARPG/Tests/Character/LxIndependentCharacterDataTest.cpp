#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 使用空参与者验证新系统独立装载、写入及跨模块联动。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxIndependentCharacterDataTest, "BraveContinent.Character.IndependentData",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxIndependentCharacterDataTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("创建临时世界"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("创建空参与者"), Actor)) return false;

	auto* Transaction = NewObject<ULxCharacterDataTransactionComponent>(Actor);
	auto* Data = NewObject<ULxCharacterDataManagementComponent>(Actor);
	Transaction->RegisterComponent();
	Data->RegisterComponent();
	Data->BaseComponentInitialize();
	TestTrue(TEXT("注册数据管理"), Transaction->HasFeature(ELxCharacterFeature::DataManagement));

	const auto Category = LxTag_CharacterState_Movement.GetTag();
	const auto Tag = LxTag_CharacterState_Movement_Running.GetTag();
	Transaction->AddStateTagFromSource(Category, Tag, TEXT("测试来源"));
	TestTrue(TEXT("来源维持状态"), Transaction->HasStateTag(Tag));
	Transaction->RemoveStateTagsFromSource(TEXT("测试来源"));
	TestFalse(TEXT("撤回来源状态"), Transaction->HasStateTag(Tag));

	FLxCharacterFactionData Faction;
	Faction.FriendlyTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("阵营.种类.市民")));
	Transaction->SetCharacterFactionData(Faction);
	TestTrue(TEXT("读取自有阵营"), Transaction->GetFactionRelation(Faction.FriendlyTags) == ELxCharacterFactionRelation::Friendly);

	FLxResourceAttributeModifier Change;
	Change.AttributeIDTag = LxTag_Attribute_Resource_Health;
	Change.ValueLimit = 100.0f;
	Change.Value = 100.0f;
	TestTrue(TEXT("增加生命值与上限"), Transaction->ModifyResourceAttribute(Change));
	FLxResourceAttributeData Health;
	TestTrue(TEXT("读回独立生命值"), Transaction->GetResourceAttribute(Change.AttributeIDTag, Health) && Health.Value >= 100.0f);
	TestTrue(TEXT("初始存活"), Transaction->IsCharacterAlive());

	Change.ValueLimit = 0.0f;
	Change.Value = -Health.Value;
	Transaction->ModifyResourceAttribute(Change);
	TestFalse(TEXT("生命耗尽触发死亡"), Transaction->IsCharacterAlive());
	TestTrue(TEXT("同步死亡标签"), Transaction->HasStateTag(Transaction->GetDeadStateTag()));
	Change.Value = 10.0f;
	Transaction->ModifyResourceAttribute(Change);
	Transaction->SetCharacterAlive();
	TestTrue(TEXT("复活时切换状态标签"), Transaction->HasStateTag(Transaction->GetAliveStateTag())
		&& !Transaction->HasStateTag(Transaction->GetDeadStateTag()));
	Data->UnregisterComponent();
	TestFalse(TEXT("解除数据功能"), Transaction->HasFeature(ELxCharacterFeature::DataManagement));
	return true;
}
#endif
