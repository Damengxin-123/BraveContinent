#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Kismet/GameplayStatics.h"
#include "LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxSource/Systems/SaveSystem/LxItemSaveData.h"

/** 早期角色档没有声望消费和镶嵌字段。校验新增记录能恢复且保留装备实例身份。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxCivicEquipmentSaveTest, "BraveContinent.Save.CivicEquipment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxCivicEquipmentSaveTest::RunTest(const FString& Parameters)
{
	const auto Staff = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.法杖.单手法杖.村里最好的法杖"));
	const auto Gem = FGameplayTag::RequestGameplayTag(TEXT("物品.材料.蓝纹玛瑙"));
	auto* Save = NewObject<ULxGameSaveData>();
	auto* Item = Cast<ULxEquipment>(ULxItemBase::CreateItemObject(Save, FLxItemQuote(Staff, 1)));
	if (!TestNotNull(TEXT("创建现有学徒法杖"), Item)
		|| !TestTrue(TEXT("法杖支持蓝纹玛瑙"), Item->SetSocketGem(Gem))) return false;

	FLxItemSaveRecord EquippedItem;
	if (!TestTrue(TEXT("捕获装备实例"), LxItemSaveData::CaptureItem(Item, EquippedItem))) return false;
	const auto Series = FGameplayTag::RequestGameplayTag(TEXT("任务.篝火新筑"));
	FLxCharacterSaveRecord& Character = Save->Players.Add(Series);
	Character.ReputationSpent.SetNum(static_cast<int32>(ELxReputationFaction::Count));
	const int32 Mages = static_cast<int32>(ELxReputationFaction::Mages);
	Character.ReputationSpent[Mages] = 20;
	auto& Quest = Character.QuestRecords.AddDefaulted_GetRef();
	Quest.QuestSeriesId = Series;
	Quest.QuestId = FGameplayTag::RequestGameplayTag(TEXT("任务.篝火新筑.Q_005_05"));
	Quest.State = ELxQuestRuntimeState::Completed;
	Character.EquipmentInstances.Add(EquippedItem.EquipmentInstanceID, EquippedItem.Equipment);

	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("使用正式存档序列化"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
	auto* Loaded = Cast<ULxGameSaveData>(UGameplayStatics::LoadGameFromMemory(Bytes));
	const auto* Record = Loaded ? Loaded->Players.Find(Series) : nullptr;
	if (!TestNotNull(TEXT("读回角色档案"), Record)) return false;
	TestTrue(TEXT("保留声望开支"), Record->ReputationSpent.IsValidIndex(Mages) && Record->ReputationSpent[Mages] == 20);
	TestTrue(TEXT("保留称号对应的任务完成状态"), Record->QuestRecords.Num() == 1
		&& Record->QuestRecords[0].QuestId == Quest.QuestId && Record->QuestRecords[0].State == ELxQuestRuntimeState::Completed);
	const auto* Equipment = Record->EquipmentInstances.Find(EquippedItem.EquipmentInstanceID);
	if (!TestNotNull(TEXT("按原实例 ID 找到装备"), Equipment)) return false;
	EquippedItem.Equipment = *Equipment;
	const auto* Restored = Cast<ULxEquipment>(LxItemSaveData::CreateItem(Loaded, EquippedItem));
	return TestTrue(TEXT("重建装备后保留镶嵌宝石和实例 ID"), Restored
		&& Restored->GetSocketGem() == Gem && Restored->GetInstanceID() == Item->GetInstanceID());
}
#endif
