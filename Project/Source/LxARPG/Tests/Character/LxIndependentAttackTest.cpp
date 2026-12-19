#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedArrow.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedAttackModules.h"
#include "Engine/Engine.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 普通参与者不挂旧装备、技能或战斗组件，使用真实新背包和动画通知验证战斗。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxIndependentAttacksTest, "BraveContinent.Character.IndependentAttacks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxIndependentAttacksTest::RunTest(const FString& Parameters)
{
	if (!LxItemConfig::GetEquipmentItemMap().IsEmpty() || !LxItemConfig::GetSkillItemMap().IsEmpty()
		|| !LxItemConfig::GetBuffItemMap().IsEmpty() || !LxItemConfig::GetMaterialItemMap().IsEmpty()
		|| !LxItemConfig::GetConsumableItemMap().IsEmpty())
	{
		AddError(TEXT("独立测试要求空静态配置环境。"));
		return false;
	}
	ON_SCOPE_EXIT { LxItemConfig::ClearItemConfig(); };
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("临时战斗世界"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	auto* Actor = World->SpawnActor<AActor>();
	auto* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	auto* T = NewObject<ULxCharacterDataTransactionComponent>(Actor);
	auto* Data = NewObject<ULxCharacterDataManagementComponent>(Actor);
	auto* Items = NewObject<ULxCharacterItemManagementComponent>(Actor);
	auto* Combat = NewObject<ULxCharacterCombatManagementComponent>(Actor);
	auto* Motion = NewObject<ULxCharacterMovementManagementComponent>(Actor);

	T->RegisterComponent();
	Data->RegisterComponent();
	Items->RegisterComponent();
	Combat->RegisterComponent();
	Motion->RegisterComponent();

	Data->BaseComponentInitialize();
	Items->BaseComponentInitialize();
	Combat->BaseComponentInitialize();

	/** 使用当前动作的真实编号与技能标识模拟动画返回点。 */
	auto Notify = [&](FName Name)
	{
		const auto State = T->GetCombatAction();
		FLxCharacterAnimationEvent Event;
		Event.CastId = State.Id;
		Event.SkillId = State.Skill;
		Event.NotifyName = Name;
		Event.bActionChannel = true;
		T->NotifyAnimationEvent(Event);
	};

	auto* Target = World->SpawnActor<AActor>();
	auto* HitBox = NewObject<UBoxComponent>(Target);
	Target->SetRootComponent(HitBox);
	HitBox->SetBoxExtent(FVector(12.00));
	HitBox->SetCollisionObjectType(ECC_Pawn);
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionResponseToAllChannels(ECR_Overlap);
	HitBox->RegisterComponent();
	Target->SetActorLocation(FVector(60.00, 0.00, 0.00));
	auto* Receiver = NewObject<ULxCharacterDataTransactionComponent>(Target);
	auto* TargetData = NewObject<ULxCharacterDataManagementComponent>(Target);
	Receiver->RegisterComponent();
	TargetData->RegisterComponent();
	TargetData->BaseComponentInitialize();
	FLxResourceAttributeModifier Health;
	Health.AttributeIDTag = LxTag_Attribute_Resource_Health;
	Health.Value = Health.ValueLimit = 100.00f;
	Receiver->ModifyResourceAttribute(Health);
	TestTrue(TEXT("左拳起手"), T->BeginBasicAttack() && T->GetCombatAction().Action == ELxCombatAction::LeftPunch);
	Notify(TEXT("近战开始"));
	Notify(TEXT("近战结束"));
	float Value = 0.00f;
	Receiver->QueryCharacterAttributeValue(Health.AttributeIDTag, Value);
	TestEqual(TEXT("真实拳击扫掠每目标只结算一次"), Value, 92.00f);
	Notify(FLxCharacterAnimationEvent::FinishName());
	static_cast<UActorComponent*>(Combat)->TickComponent(0.01f, LEVELTICK_All, &Combat->PrimaryComponentTick);
	TestTrue(TEXT("按住后下一招右拳"), T->GetCombatAction().Action == ELxCombatAction::RightPunch);
	T->EndBasicAttack();
	Notify(FLxCharacterAnimationEvent::FinishName());
	TestTrue(TEXT("松键后动作释放"), T->IsCloseCombatIdle());

	auto* Shield = NewObject<UBoxComponent>(Actor);
	Shield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shield->RegisterComponent();
	FLxBlockRequest Block;
	Block.ShieldCollision = Shield;
	TestTrue(TEXT("举盾准备"), T->StartBlock(Block));
	TestFalse(TEXT("未举稳不可格挡"), T->CanBlockContact(Shield, -FVector::ForwardVector));
	Notify(TEXT("格挡保持"));
	TestTrue(TEXT("正面盾面格挡"), T->CanBlockContact(Shield, -FVector::ForwardVector));
	TestFalse(TEXT("背面击中不格挡"), T->CanBlockContact(Shield, FVector::ForwardVector));
	TestFalse(TEXT("格挡时不能出拳"), T->Attack());
	T->EndBlock();
	Notify(FLxCharacterAnimationEvent::FinishName());
	TestTrue(TEXT("收盾恢复碰撞和占用"), Shield->GetCollisionEnabled() == ECollisionEnabled::NoCollision && T->IsCloseCombatIdle());

	const auto First = FGameplayTag::RequestGameplayTag(TEXT("物品.技能.碎岩重击"));
	const auto Second = FGameplayTag::RequestGameplayTag(TEXT("物品.技能.重盾猛击"));
	auto* Def = NewObject<ULxEquipmentVisualDefinition>();
	Def->Use = ELxEquipmentUse::Melee;
	Def->MeleeSkills = {First, Second};
	Def->CollisionCenterMeters = FVector(0.60, 0.00, 0.00);
	for (const auto Id : Def->MeleeSkills)
	{
		FLxSkillItemInformation Skill;
		Skill.ItemIDTag = Id;
		Skill.SkillFlow = NewObject<ULxSkillFlowAsset>();
		auto* Event = NewObject<ULxSkillFlowNode>(Skill.SkillFlow);
		auto* Window = NewObject<ULxSkillFlowNode>(Skill.SkillFlow);
		Event->Id = FGuid::NewGuid();
		Window->Id = FGuid::NewGuid();
		Window->Kind = ELxSkillFlowNodeKind::WeaponWindow;
		Window->Lifetime = ELxSkillFlowLifetime::Independent;
		Event->Next.Add(Window->Id);
		Skill.SkillFlow->Nodes = {Event, Window};
		LxItemConfig::SetSkillItemData(Skill);
	}
	FLxEquipmentInformation Weapon;
	Weapon.ItemIDTag = LxTag_Item_Equipment_Weapon;
	Weapon.ItemType = ELxItemType::Equipment;
	Weapon.EquipmentType = ELxEquipmentType::OneHandedWeapon;
	Weapon.VisualDefinition = Def;
	LxItemConfig::SetEquipmentItemData(Weapon);
	TArray<ULxItemSlotData*> Slots;
	T->GetAllEquipment(Slots);
	if (Slots.IsEmpty()) return false;
	/** 直接构建临时装备实例，避免读写正式装备表。 */
	auto Equip = [&](FGameplayTag Tag)
	{
		auto* Item = ULxItemBase::CreateItemObject(Items, FLxItemQuote(Tag, 1));
		return Item && T->SetEquipmentItem(Slots[0], Item);
	};
	TestTrue(TEXT("新武器授予连击招式"), Equip(Weapon.ItemIDTag) && T->IsBasicAttackSkill(Second));
	TestTrue(TEXT("第一招"), T->Attack() && T->GetCombatAction().Skill == First);
	Notify(FLxCharacterAnimationEvent::ReleaseName());
	TestTrue(TEXT("武器有效期"), T->GetCombatAction().bWindow);
	for (TActorIterator<ALxSkillFlowExecution> It(World); It; ++It)
		if (It->UsesCombatTransaction()) It->Tick(0.01f);
	Receiver->QueryCharacterAttributeValue(Health.AttributeIDTag, Value);
	TestEqual(TEXT("武器扫掠命中只结算一次武器伤害"), Value, 62.00f);
	Notify(FLxCharacterAnimationEvent::FinishName());
	TestTrue(TEXT("第二招"), T->Attack() && T->GetCombatAction().Skill == Second);
	T->CancelCombatAction();
	TestTrue(TEXT("取消后不保留占用"), T->IsCloseCombatIdle() && !T->GetManagedCastId().IsValid());

	Weapon.VisualDefinition.Reset();
	Weapon.ItemIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.猎弓"));
	LxItemConfig::SetEquipmentItemData(Weapon);
	TestTrue(TEXT("切换弓"), Equip(Weapon.ItemIDTag) && T->HasBow());
	FLxMaterialInformation Ammo;
	Ammo.ItemIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.材料.箭矢"));
	Ammo.ItemType = ELxItemType::Material;
	Ammo.ItemCountMax = 100;
	LxItemConfig::SetMaterialItemData(Ammo);
	TestTrue(TEXT("无弹药拒绝离弦"), T->BeginBasicAttack() && !T->EndBasicAttack());
	TestTrue(TEXT("选择实体箭"), T->AddItemList({FLxItemQuote(Ammo.ItemIDTag, 5)}) && T->SelectBowAmmo(Ammo.ItemIDTag));
	TestTrue(TEXT("按住拉弓"), T->BeginBasicAttack());
	World->TimeSeconds += 0.50;
	TestEqual(TEXT("半秒拉弦"), T->GetBowDraw(), 0.50f);
	TestTrue(TEXT("松弦扣除一箭"), T->EndBasicAttack(FVector::ForwardVector)
		&& T->CheckHaveItemList({FLxItemQuote(Ammo.ItemIDTag, 4)}) && !T->CheckHaveItemList({FLxItemQuote(Ammo.ItemIDTag, 5)}));
	for (TActorIterator<ALxManagedArrow> It(World); It; ++It)
	{
		It->Tick(0.05f);
		break;
	}
	Receiver->QueryCharacterAttributeValue(Health.AttributeIDTag, Value);
	TestEqual(TEXT("半拉弓的箭矢扫掠结算"), Value, 47.00f);
	Notify(FLxCharacterAnimationEvent::FinishName());
	FLxResourceAttributeModifier Mana;
	Mana.AttributeIDTag = LxTag_Attribute_Resource_Mana;
	Mana.ValueLimit = Mana.Value = 10.00f;
	T->ModifyResourceAttribute(Mana);
	TestTrue(TEXT("魔力箭独立支付"), T->SetMagicArrowHeld(true) && T->SetMagicArrowHeld(false));
	T->QueryCharacterAttributeValue(Mana.AttributeIDTag, Value);
	TestEqual(TEXT("魔力箭消耗八点"), Value, 2.00f);
	Notify(FLxCharacterAnimationEvent::FinishName());
	Weapon.ItemIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.弩.矮人连发机关弩"));
	LxItemConfig::SetEquipmentItemData(Weapon);
	TestTrue(TEXT("切换机关弩并开始连发"), Equip(Weapon.ItemIDTag) && T->HasRepeatingCrossbow() && T->Attack() && T->GetCrossbowShotsRemaining() == 2);
	// 使用与计时器相同的回调验证后续两发和装填，避免测试依赖真实帧率。
	Combat->Ranged->Fire();
	Combat->Ranged->Fire();
	TestTrue(TEXT("三发耗尽后进入装填"), T->GetCrossbowShotsRemaining() == 0 && T->IsCrossbowReloading()
		&& World->GetTimerManager().TimerExists(Combat->Ranged->ReloadTimer) && !T->Attack());
	Combat->Ranged->Reload();
	Notify(FLxCharacterAnimationEvent::FinishName());
	TestTrue(TEXT("装填恢复三发且允许重新开始"), T->GetCrossbowShotsRemaining() == 3 && !T->IsCrossbowReloading() && T->Attack());
	T->SetCharacterDead();
	TestFalse(TEXT("死亡后撤销待发箭矢"), World->GetTimerManager().TimerExists(Combat->Ranged->BurstTimer));
	// 引擎原生角色只提供胶囊和移动执行器，验证闪避不依赖原角色装备或旧战斗组件。
	auto* Dodger = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FVector(500.00, 0.00, 0.00), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("闪避测试角色"), Dodger)) return false;
	auto* D = NewObject<ULxCharacterDataTransactionComponent>(Dodger);
	auto* DData = NewObject<ULxCharacterDataManagementComponent>(Dodger);
	auto* DCombat = NewObject<ULxCharacterCombatManagementComponent>(Dodger);
	auto* DMove = NewObject<ULxCharacterMovementManagementComponent>(Dodger);

	D->RegisterComponent();
	DData->RegisterComponent();
	DCombat->RegisterComponent();
	DMove->RegisterComponent();
	auto* DControl = NewObject<ULxCharacterMovementControlComponent>(Dodger);
	DControl->RegisterComponent();
	DControl->BaseComponentInitialize();

	DData->BaseComponentInitialize();
	DCombat->BaseComponentInitialize();
	auto* Movement = Dodger->GetCharacterMovement();
	Movement->SetMovementMode(MOVE_Walking);
	TestTrue(TEXT("后撤由运动层提交根运动"), D->Dodge() && D->IsDodging() && Movement->GetRootMotionSource(TEXT("事务闪避")).IsValid());
	D->CancelCombatAction();
	TestTrue(TEXT("侧跳由运动层提交根运动"), D->TrySideHop(FVector::ForwardVector, FVector::RightVector, 0.64f)
		&& Movement->GetRootMotionSource(TEXT("事务侧跳")).IsValid());
	D->CancelCombatAction();
	TestFalse(TEXT("闪避取消后解除占用"), D->IsDodging());
	TestTrue(TEXT("死亡停止攻击和格挡"), T->GetCombatAction().Action == ELxCombatAction::Idle && !T->IsHoldingShield());
	return true;
}
#endif
