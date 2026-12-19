#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxHouseFurniture.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerControlComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "EngineUtils.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxEntryEffectDataModule.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "UObject/UnrealType.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTableConfig.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTreeAsset.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 在无旧组件的临时世界中，验证六类业务全部经事务接口完成。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxIndependentItemManagementTest, "BraveContinent.Character.IndependentItems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxIndependentItemManagementTest::RunTest(const FString& Parameters)
{
	// 只在尚未装载游戏资料的独立测试进程提供临时配置，不覆盖已有游戏会话。
	if (!LxItemConfig::GetMaterialItemMap().IsEmpty() || !LxItemConfig::GetEquipmentItemMap().IsEmpty()
		|| !LxItemConfig::GetConsumableItemMap().IsEmpty() || !LxItemConfig::GetBuffItemMap().IsEmpty()
		|| !LxItemConfig::GetSkillItemMap().IsEmpty() || LxProfessionConfig::GetProfessionTree())
	{
		AddError(TEXT("已有游戏静态数据，请在独立的空编辑器测试进程运行。"));
		return false;
	}
	ON_SCOPE_EXIT { LxItemConfig::ClearItemConfig(); LxProfessionConfig::SetProfessionTree(nullptr); };

	FLxMaterialInformation Gold;
	Gold.ItemIDTag = LxTag_Item_Material_Currency_Gold;
	Gold.ItemType = ELxItemType::Material;
	Gold.ItemCountMax = 100;
	LxItemConfig::SetMaterialItemData(Gold);
	FLxEquipmentInformation Weapon;
	Weapon.ItemIDTag = LxTag_Item_Equipment_Weapon;
	Weapon.ItemType = ELxItemType::Equipment;
	LxItemConfig::SetEquipmentItemData(Weapon);
	auto Satchel = Weapon;
	Satchel.ItemIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.背包扩展"));
	LxItemConfig::SetEquipmentItemData(Satchel);
	FLxSkillItemInformation Skill;
	Skill.ItemIDTag = LxTag_Item_Skill;
	Skill.ItemType = ELxItemType::Skill;
	Skill.SkillFlow = NewObject<ULxSkillFlowAsset>();
	auto* Start = NewObject<ULxSkillFlowNode>(Skill.SkillFlow);
	auto* Marker = NewObject<ULxSkillFlowNode>(Skill.SkillFlow);
	Start->Id = FGuid::NewGuid();
	Marker->Id = FGuid::NewGuid();
	Marker->Kind = ELxSkillFlowNodeKind::Marker;
	Marker->Lifetime = ELxSkillFlowLifetime::Independent;
	Start->Next.Add(Marker->Id);
	Skill.SkillFlow->Nodes = {Start, Marker};
	LxItemConfig::SetSkillItemData(Skill);
	FLxBuffInformation Buff;
	Buff.ItemIDTag = LxTag_Item_Buff;
	Buff.ItemType = ELxItemType::Buff;
	LxItemConfig::SetBuffItemData(Buff);
	auto* Tree = NewObject<ULxProfessionTreeAsset>();
	auto* Job = NewObject<ULxProfessionTreeDefinition>(Tree);
	Job->ProfessionID = FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.魔法师.见习魔法师"));
	FLxConsumableInformation Book;
	Book.ItemCountMax = 1;
	Book.ProfessionToLearn = Job->ProfessionID;
	LxItemConfig::SetConsumableItemData(Book);
	Tree->Professions.Add(Job);
	LxProfessionConfig::SetProfessionTree(Tree);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("临时世界"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	// 直接生成玩家，验证默认功能注册、模块归属和同一份背包的读写。
	{
		auto* Player = World->SpawnActor<ALxPlayerCharacter>();
		if (!TestNotNull(TEXT("玩家角色"), Player)) return false;
		auto* Interface = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		auto* ItemManager = Player->FindComponentByClass<ULxCharacterItemManagementComponent>();
		auto* Save = Player->GetCharacterSaveComponent();
		if (!Interface || !ItemManager || !Save) return false;
		ItemManager->BaseComponentInitialize();
		// 真实默认角色必须能够在没有旧角色组件的情况下完成业务。
		const TSet<FName> Removed = { TEXT("LxCharacterLocomotionComponent"), TEXT("LxCharacterAnimationProcessComponent"),
			TEXT("LxCharacterContentComponent"), TEXT("LxCharacterAttributeComponent"), TEXT("LxCharacterEffectComponent"),
			TEXT("LxCharacterDataTransferComponent"), TEXT("LxCharacterCombatComponent"), TEXT("LxCharacterTestComponent"),
			TEXT("LxItemManufacturingComponent"), TEXT("LxEquipmentVisualComponent"), TEXT("LxRestComponent") };
		for (auto* Part : Player->GetComponents())
			if (Part) TestFalse(*FString::Printf(TEXT("无旧组件 %s"), *Part->GetName()), Removed.Contains(Part->GetClass()->GetFName()));
		for (auto Feature : {ELxCharacterFeature::Companion, ELxCharacterFeature::Rest, ELxCharacterFeature::Save,
			ELxCharacterFeature::MovementControl,
			ELxCharacterFeature::Backpack, ELxCharacterFeature::Equipment, ELxCharacterFeature::Buff,
			ELxCharacterFeature::SkillInventory, ELxCharacterFeature::Profession, ELxCharacterFeature::Quest,
			ELxCharacterFeature::Manufacturing, ELxCharacterFeature::Appearance, ELxCharacterFeature::Casting,
			ELxCharacterFeature::Aiming})
			TestTrue(*UEnum::GetValueAsString(Feature), Interface->HasFeature(Feature));
		TestTrue(TEXT("输入和交互各自注册"), Interface->HasFeature(ELxCharacterFeature::PlayerInput)
			&& Interface->HasFeature(ELxCharacterFeature::Interaction));
		TestTrue(TEXT("瞄准归战斗，交互归探测"), FLxCharacterTestAccess::Aim(Player)->GetOuter() == Player->FindComponentByClass<ULxCharacterCombatManagementComponent>()
			&& FLxCharacterTestAccess::Interaction(Player)->GetOuter() == Player->FindComponentByClass<ULxPlayerInteractionProbeComponent>());
		TestTrue(TEXT("制造模块归物品管理"), FLxCharacterTestAccess::Manufacturing(Player)->GetOuter() == ItemManager);
		Save->SetSessionIdentity(Gold.ItemIDTag);
		auto* Archive = NewObject<ULxGameSaveData>();
#if WITH_EDITOR
		if (!TestTrue(TEXT("编辑器测试接口直接发放"), Interface->AddTestItemToBackpack(Gold.ItemIDTag, 7))) return false;
#else
		if (!TestTrue(TEXT("物品事务发放"), Interface->AddItemList({FLxItemQuote(Gold.ItemIDTag, 7)}))) return false;
#endif
		auto* First = Interface->GetBackpackSlotAt(0);
		if (!First || !First->GetItem()) return false;
		TestTrue(TEXT("家园储物通过真实背包宿主定位玩家"), LxHouseFurniture::ResolveStoragePlayer(First->GetOuter()) == Player);
		TestNull(TEXT("同角色的其他对象不能冒充背包"), LxHouseFurniture::ResolveStoragePlayer(ItemManager));
		Save->GetShortcutSlot(0)->SetItem(First->GetItem(), false);
		if (!TestTrue(TEXT("存档组件收集物品"), Save->CaptureSaveData(Archive))) return false;
		Interface->RemoveItemList({FLxItemQuote(Gold.ItemIDTag, 7)});
		TestTrue(TEXT("清空后分发存档"), Interface->GetGoldCount() == 0 && Save->RestoreSaveData(Archive));
		TestTrue(TEXT("快捷栏绑定读档后的物品"), Interface->GetGoldCount() == 7
			&& Save->GetShortcutSlot(0)->GetItem() == Interface->GetBackpackSlotAt(0)->GetItem());
	}
	auto* Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("空参与者"), Actor)) return false;
	auto* T = NewObject<ULxCharacterDataTransactionComponent>(Actor);
	auto* Data = NewObject<ULxCharacterDataManagementComponent>(Actor);
	auto* Items = NewObject<ULxCharacterItemManagementComponent>(Actor);
	T->RegisterComponent();
	Data->RegisterComponent();
	Items->RegisterComponent();
	Data->BaseComponentInitialize();
	Items->BaseComponentInitialize();
	TestTrue(TEXT("注册物品管理"), T->HasFeature(ELxCharacterFeature::ItemManagement));
	TestTrue(TEXT("批量入包"), T->AddItemList({FLxItemQuote(Gold.ItemIDTag, 12), FLxItemQuote(Weapon.ItemIDTag, 1)}));
	TestTrue(TEXT("扣除金币"), T->RemoveItemList({FLxItemQuote(Gold.ItemIDTag, 2)}) && T->GetGoldCount() == 10);
	TestTrue(TEXT("超额扣除保留余额"), !T->RemoveItemList({FLxItemQuote(Gold.ItemIDTag, 11)}) && T->GetGoldCount() == 10);
	TArray<ULxItemSlotData*> Slots;
	T->GetAllEquipment(Slots);
	auto* Source = T->GetBackpackSlotAt(1);
	if (!Slots.IsEmpty() && Source && Source->IsValid())
	{
		T->MoveEquipmentItem(Slots[0], Source);
		TestTrue(TEXT("武器唯一实例移入装备栏"), T->HasEquippedItem(Weapon.ItemIDTag.GetTagName()) && !Source->IsValid());
		T->MoveEquipmentItem(Source, Slots[0]);
		TestTrue(TEXT("卸下武器返回原格"), Source->IsValid() && !T->HasEquippedItem(Weapon.ItemIDTag.GetTagName()));
	}
	else AddError(TEXT("未创建背包或装备槽位"));
	auto* Active = T->AddBuff(Buff.ItemIDTag);
	TestTrue(TEXT("独立增益添加和移除"), Active && T->RemoveBuff(Active));

	// 仅向临时增益写入两条不同周期的恢复词条，避免改写全局词条库。
	auto* Entries = FindObject<ULxEntryEffectDataModule>(Data, TEXT("角色词条生效模块"));
	auto* Timed = T->AddBuff(Buff.ItemIDTag, 1.00f, 0.40f);
	auto* Property = FindFProperty<FStructProperty>(ULxEntryObjectAttributeRecovery::StaticClass(), TEXT("AttributeRecoveryData"));
	if (!TestNotNull(TEXT("独立词条模块"), Entries) || !TestNotNull(TEXT("限时增益"), Timed)
		|| !TestNotNull(TEXT("恢复配置"), Property)) return false;
	FLxResourceAttributeModifier Mana;
	Mana.AttributeIDTag = LxTag_Attribute_Resource_Mana;
	Mana.ValueLimit = 100.00f;
	T->ModifyResourceAttribute(Mana);
	for (const float Interval : {0.20f, 0.30f})
	{
		auto* Entry = NewObject<ULxEntryObjectAttributeRecovery>(Timed);
		FLxEntryQuote Quote;
		Quote.EntryCD = Interval;
		Entry->InitEntry(Quote);
		auto* Recovery = Property->ContainerPtrToValuePtr<FLxEntryAttributeRecovery>(Entry);
		Recovery->AttributeIDTag = Mana.AttributeIDTag;
		Recovery->EntryValue = Interval < 0.30f ? 2.00f : 5.00f;
		Timed->GetItemEntryList().Add(Entry);
	}
	T->AddBuff(Buff.ItemIDTag, 1.00f, 0.40f);
	/** 用临时世界时间逐步推进到边界，并读取事务接口中的魔力。 */
	auto Advance = [&](double Seconds)
	{
		World->TimeSeconds += Seconds;
		World->GetSubsystem<ULxWorldScheduler>()->Tick(static_cast<float>(Seconds));
		float Value = 0.00f;
		T->QueryCharacterAttributeValue(Mana.AttributeIDTag, Value);
		return Value;
	};
	TestTrue(TEXT("启动统一词条时钟"), World->GetSubsystem<ULxWorldScheduler>()->Subscribed(ELxPulse::Effects, Entries));
	FLxResourceAttributeData LoadedMana;
	TestTrue(TEXT("仅恢复类词条不会重置资源上限"), T->GetResourceAttribute(Mana.AttributeIDTag, LoadedMana) && LoadedMana.ValueLimit >= 100.00f);
	const float Initial = Advance(0.00);
	TestEqual(TEXT("首个完整周期之前不结算"), Advance(0.10), Initial);
	T->AddBuff(Buff.ItemIDTag, 1.00f, 0.30f);
	TestEqual(TEXT("续期保留原周期"), Advance(0.10), Initial + 2.00f);
	TestEqual(TEXT("同一时刻不会重复结算"), Advance(0.00), Initial + 2.00f);
	TestEqual(TEXT("第二条词条独立计时"), Advance(0.10), Initial + 7.00f);
	TestEqual(TEXT("到期边界结算末次效果"), Advance(0.10), Initial + 9.00f);
	TArray<ULxBuff*> Remaining;
	T->GetActiveBuffs(Remaining);
	TestTrue(TEXT("到期撤回并停表"), Remaining.IsEmpty() && !World->GetSubsystem<ULxWorldScheduler>()->Subscribed(ELxPulse::Effects, Entries));
	TestEqual(TEXT("到期后不重复结算"), Advance(0.30), Initial + 9.00f);
	T->SyncEquipmentGrantedSkillItems({Skill.ItemIDTag});
	TestTrue(TEXT("装备授予技能"), T->FindSkillItemByTagID(Skill.ItemIDTag) != nullptr);
	auto* Combat = NewObject<ULxCharacterCombatManagementComponent>(Actor);
	Combat->RegisterComponent();
	Combat->BaseComponentInitialize();
	const FLxSkillCastContext Request;
	const auto Input = ELxSkillReleaseInputState::Start;
	TestFalse(TEXT("缺少动作执行能力时不占用施法"), T->SubmitSkillInput(Skill.ItemIDTag, Input, Request, {}));
	auto* Motion = NewObject<ULxCharacterMovementManagementComponent>(Actor);

	Motion->RegisterComponent();

	TestTrue(TEXT("运动功能独立注册"), T->HasFeature(ELxCharacterFeature::MovementManagement));
	TestNotNull(TEXT("挂载战斗和运动后保留装备技能"), T->FindSkillItemByTagID(Skill.ItemIDTag));
	TestTrue(TEXT("按技能编号发起施法"), T->SubmitSkillInput(Skill.ItemIDTag, Input, Request, {}));
	const FGuid FirstCast = T->GetManagedCastId();
	TestTrue(TEXT("动作等待释放通知"), FirstCast.IsValid() && T->GetManagedCastState() == ELxSkillCastState::DirectReleasing);
	/** 仅统计这次临时世界中新事务施法生成的实例。 */
	auto CountFlows = [World]()
	{
		int32 Count = 0;
		for (TActorIterator<ALxSkillFlowExecution> It(World); It; ++It)
			if (It->UsesCombatTransaction()) ++Count;
		return Count;
	};
	FLxCharacterAnimationEvent Notify;
	Notify.bActionChannel = true;
	Notify.CastId = FGuid::NewGuid();
	Notify.SkillId = Skill.ItemIDTag;
	Notify.NotifyName = FLxCharacterAnimationEvent::ReleaseName();
	T->NotifyAnimationEvent(Notify);
	TestEqual(TEXT("忽略过期通知"), CountFlows(), 0);
	Notify.CastId = FirstCast;
	Notify.SkillId = FGameplayTag();
	T->NotifyAnimationEvent(Notify);
	TestEqual(TEXT("同一动作忽略错误技能标签"), CountFlows(), 0);
	Notify.SkillId = Skill.ItemIDTag;
	T->NotifyAnimationEvent(Notify);
	T->NotifyAnimationEvent(Notify);
	TestEqual(TEXT("释放通知重复仍只生成一次"), CountFlows(), 1);
	Notify.NotifyName = FLxCharacterAnimationEvent::FinishName();
	T->NotifyAnimationEvent(Notify);
	TestTrue(TEXT("动作结束释放占用"), T->GetManagedCastState() == ELxSkillCastState::Idle);
	TestTrue(TEXT("开始下一次施法"), T->SubmitSkillInput(Skill.ItemIDTag, Input, Request, {}));
	Notify.CastId = T->GetManagedCastId();
	T->SetCharacterDead();
	Notify.NotifyName = FLxCharacterAnimationEvent::ReleaseName();
	T->NotifyAnimationEvent(Notify);
	TestTrue(TEXT("死亡取消且延迟通知失效"), T->GetManagedCastState() == ELxSkillCastState::Idle && CountFlows() == 1);
	T->SetCharacterAlive();
	TestTrue(TEXT("复活后可再次施放"), T->SubmitSkillInput(Skill.ItemIDTag, Input, Request, {}));
	Notify.CastId = T->GetManagedCastId();
	Notify.NotifyName = FLxCharacterAnimationEvent::FinishName();
	T->NotifyAnimationEvent(Notify);
	TestTrue(TEXT("缺少释放点时动作结束只取消"), T->GetManagedCastState() == ELxSkillCastState::Idle && CountFlows() == 1);
	T->SyncEquipmentGrantedSkillItems({});
	TestTrue(TEXT("卸装回收技能"), T->FindSkillItemByTagID(Skill.ItemIDTag) == nullptr);
	TestTrue(TEXT("职业书入包"), T->AddItemList({FLxItemQuote(Book.ItemIDTag, 1)}));
	TestTrue(TEXT("使用职业书学会职业"), T->UseBackpackItem(2) && T->HasProfession(Job->ProfessionID));
	TestTrue(TEXT("消耗最后一本后清空槽位"), !T->GetBackpackSlotAt(2)->IsValid());
	TestTrue(TEXT("重复学习时保留职业书"), T->AddItemList({FLxItemQuote(Book.ItemIDTag, 1)})
		&& !T->UseBackpackItem(2) && T->GetBackpackSlotAt(2)->IsValid());
	TestTrue(TEXT("职业联动符文"), T->GetRuneBook().Learned.Contains(FName(TEXT("ExtraProjectilesI"))));

	const auto Capacity = T->GetTotalSlotCount();
	float Before = 0.0f, After = 0.0f;
	T->QueryCharacterAttributeValue(LxTag_Attribute_Action_CarryWeight, Before);
	TestTrue(TEXT("使用行囊扩容"), T->AddItemList({FLxItemQuote(Satchel.ItemIDTag, 1)})
		&& T->UseBackpackItem(3) && T->GetTotalSlotCount() == Capacity + 16 && T->HasDimensionalSatchel());
	TestTrue(TEXT("扩容效果进入独立属性系统"), T->QueryCharacterAttributeValue(LxTag_Attribute_Action_CarryWeight, After)
		&& FMath::IsNearlyEqual(After, Before + 50.0f));

	FLxQuestRuntimeRecord Quest;
	Quest.QuestSeriesId = FGameplayTag::RequestGameplayTag(TEXT("任务.新手任务"));
	Quest.QuestId = FGameplayTag::RequestGameplayTag(TEXT("任务.新手任务.练练手"));
	Quest.State = ELxQuestRuntimeState::Completed;
	TestTrue(TEXT("任务记录恢复"), T->RestoreQuestSaveData({Quest}) && T->IsQuestCompleted(Quest.QuestSeriesId, Quest.QuestId));
	TestTrue(TEXT("拒绝重复任务记录"), !T->RestoreQuestSaveData({Quest, Quest}) && T->GetAllQuestRecords().Num() == 1);
	Items->UnregisterComponent();
	TestFalse(TEXT("注销物品管理"), T->HasFeature(ELxCharacterFeature::ItemManagement));
	return true;
}
#endif
