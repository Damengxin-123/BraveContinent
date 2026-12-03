#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Character/BCCharacter.h"
#include "Character/BCCharacterDefinition.h"
#include "CharacterSystem/BCAttributeSet.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "CharacterSystem/BCCharacterAttackComponent.h"
#include "CharacterSystem/BCCharacterInteractionComponent.h"
#include "CharacterSystem/BCGameplayDefinitions.h"
#include "CharacterSystem/BCInteractionActor.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	/** 独立测试世界，避免修改编辑器中正在制作的关卡。 */
	struct FBCSystemTestWorld
	{
		/** 当前独立世界。 */
		UWorld* World = nullptr;
		/** 创建世界上下文。 */
		FBCSystemTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			// 接口通过 ProcessEvent 分发，必须先完成世界的 Actor 初始化阶段。
			World->InitializeActorsForPlay(FURL());
		}
		/** 退出测试时完整销毁世界。 */
		~FBCSystemTestWorld() { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); }
		/** 创建使用独立配置的角色。 */
		ABCCharacter* Spawn(int32 Capacity = 20, FVector Location = FVector::ZeroVector)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ABCCharacter* Unit = World->SpawnActor<ABCCharacter>(Location, FRotator::ZeroRotator, Params);
			UBCCharacterDefinition* Definition = NewObject<UBCCharacterDefinition>(Unit);
			Definition->BackpackCapacity = Capacity;
			Unit->InitializeMechanics(Definition);
			return Unit;
		}
	};
	/** 构造属性词条测试输入。 */
	FBCGameplayEntry Attribute(EBCAttribute Id, float Amount, EBCModifier Operation = EBCModifier::Add)
	{
		FBCGameplayEntry Entry;
		Entry.Attribute = Id;
		Entry.Magnitude = Amount;
		Entry.Modifier = Operation;
		return Entry;
	}
	/** 构造物品数量测试输入。 */
	FBCGameplayEntry ItemEntry(UBCItemDefinition* Item, int32 Count)
	{
		FBCGameplayEntry Entry;
		Entry.Type = EBCEntryType::Item;
		Entry.Item = Item;
		Entry.Count = Count;
		return Entry;
	}
	/** 通过公开效果包接口提交测试数据。 */
	FBCOperationResult Apply(ABCCharacter* Unit, const TArray<FBCGameplayEntry>& Entries, EBCApplyPolicy Policy, const FBCEffectSource& Source)
	{
		FBCEffectPackage Package;
		Package.Policy = Policy;
		Package.Entries = Entries;
		return Unit->GetEffects()->ApplyPackage(Package, Source);
	}
	/** 查询实际库存中对应模板的实例，避免用排序后的索引作为身份。 */
	FGuid Instance(ABCCharacter* Unit, UBCItemDefinition* Item)
	{
		for (const FBCItemStack& Stack : Unit->GetContent()->GetItems()) if (Stack.Definition == Item) return Stack.InstanceId;
		return FGuid();
	}
}

/** 验证多来源撤销、属性重算、整包回滚、装备交换和 Buff 时间边界。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBCContentEffectsTest, "BraveContinent.CharacterSystem.ContentEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBCContentEffectsTest::RunTest(const FString& Parameters)
{
	FBCSystemTestWorld Fixture;
	ABCCharacter* Unit = Fixture.Spawn();
	UBCCharacterContentComponent* Content = Unit->GetContent();
	UBCCharacterEffectComponent* Effects = Unit->GetEffects();
	const FBCEffectSource A = Effects->MakeSource(EBCSourceKind::Buff, TEXT("来源甲"), Unit);
	const FBCEffectSource B = Effects->MakeSource(EBCSourceKind::Buff, TEXT("来源乙"), Unit);
	const auto First = Apply(Unit, {Attribute(EBCAttribute::AttackPower, 10.00f)}, EBCApplyPolicy::Persistent, A);
	TestTrue(TEXT("来源甲安装"), First.bSuccess);
	Apply(Unit, {Attribute(EBCAttribute::AttackPower, 0.50f, EBCModifier::BasePercent)}, EBCApplyPolicy::Persistent, B);
	TestEqual(TEXT("按基础值计算百分比"), Content->GetAttribute(EBCAttribute::AttackPower), 25.00f);
	const auto Updated = Apply(Unit, {Attribute(EBCAttribute::AttackPower, 20.00f)}, EBCApplyPolicy::Persistent, A);
	TestEqual(TEXT("同来源更新复用句柄"), Updated.Handle, First.Handle);
	TestEqual(TEXT("更新不会累计旧贡献"), Content->GetAttribute(EBCAttribute::AttackPower), 35.00f);
	Effects->RevokeSource(A.SourceId);
	TestEqual(TEXT("移除甲保留乙"), Content->GetAttribute(EBCAttribute::AttackPower), 15.00f);
	Effects->RevokeSource(B.SourceId);
	TestEqual(TEXT("全部撤销恢复基础值"), Content->GetAttribute(EBCAttribute::AttackPower), 10.00f);
	TestFalse(TEXT("重复撤销不再生效"), Effects->RevokeEffect(First.Handle).bSuccess);

	UBCSkillDefinition* SharedSkill = NewObject<UBCSkillDefinition>(Unit);
	SharedSkill->Id = TEXT("SharedSkill");
	FBCGameplayEntry Skill;
	Skill.Type = EBCEntryType::Skill;
	Skill.Skill = SharedSkill;
	FBCGameplayEntry State;
	State.Type = EBCEntryType::State;
	State.StateId = TEXT("State.Rooted");
	Apply(Unit, {Skill, State}, EBCApplyPolicy::Persistent, A);
	Apply(Unit, {Skill, State}, EBCApplyPolicy::Persistent, B);
	Effects->RevokeSource(A.SourceId);
	TestTrue(TEXT("共享技能保留另一来源"), Content->HasSkill(SharedSkill));
	TestTrue(TEXT("共享状态保留另一来源"), Content->HasState(State.StateId));
	Effects->RevokeSource(B.SourceId);
	TestFalse(TEXT("最后来源结束后技能消失"), Content->HasSkill(SharedSkill));
	TestFalse(TEXT("最后来源结束后状态消失"), Content->HasState(State.StateId));

	const auto Parent = Apply(Unit, {Attribute(EBCAttribute::Armor, 2.00f)}, EBCApplyPolicy::Persistent, A);
	FBCEffectSource Child = B;
	Child.ParentHandle = Parent.Handle;
	Apply(Unit, {Attribute(EBCAttribute::Armor, 3.00f)}, EBCApplyPolicy::Persistent, Child);
	Effects->RevokeEffect(Parent.Handle);
	TestEqual(TEXT("父来源撤销清理子来源"), Content->GetAttribute(EBCAttribute::Armor), 0.00f);
	TestFalse(TEXT("过期父来源拒绝新提交"), Apply(Unit, {Attribute(EBCAttribute::Armor, 8.00f)}, EBCApplyPolicy::Persistent, Child).bSuccess);

	UBCBuffDefinition* Buff = NewObject<UBCBuffDefinition>(Unit);
	Buff->Id = TEXT("TimedBuff");
	Buff->DurationSeconds = 1.00f;
	Buff->PeriodSeconds = 0.25f;
	Buff->Entries = {Attribute(EBCAttribute::AttackPower, 4.00f)};
	FBCGameplayEntry Period;
	Period.Type = EBCEntryType::Resource;
	Period.Resource = EBCResource::Mana;
	Period.Magnitude = -2.00f;
	Buff->PeriodicEntries = {Period};
	FBCGameplayEntry GrantBuff;
	GrantBuff.Type = EBCEntryType::Buff;
	GrantBuff.Buff = Buff;
	Apply(Unit, {GrantBuff}, EBCApplyPolicy::Instant, A);
	Apply(Unit, {GrantBuff}, EBCApplyPolicy::Instant, A);
	TestEqual(TEXT("同来源增益刷新不重复叠加"), Content->GetBuffs().Num(), 1);
	Apply(Unit, {GrantBuff}, EBCApplyPolicy::Instant, B);
	TestEqual(TEXT("不同来源独立实例"), Content->GetBuffs().Num(), 2);
	Effects->TickComponent(1.00f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("跨帧累计不丢周期且不越过到期"), Content->GetResource(EBCResource::Mana), 64.00f);
	TestEqual(TEXT("到期移除增益贡献"), Content->GetAttribute(EBCAttribute::AttackPower), 10.00f);
	TestEqual(TEXT("到期移除增益数据"), Content->GetBuffs().Num(), 0);

	UBCProfessionDefinition* Profession = NewObject<UBCProfessionDefinition>(Unit);
	Profession->Id = TEXT("Adventurer");
	Profession->LevelEntries = {Attribute(EBCAttribute::AttackPower, 2.00f)};
	FBCGameplayEntry Learn;
	Learn.Type = EBCEntryType::Profession;
	Learn.Profession = Profession;
	Apply(Unit, {Learn}, EBCApplyPolicy::Instant, A);
	FBCGameplayEntry Experience = Learn;
	Experience.Type = EBCEntryType::Experience;
	Experience.Magnitude = 100.00f;
	Apply(Unit, {Experience}, EBCApplyPolicy::Instant, A);
	TestEqual(TEXT("职业升级只计算当前等级贡献"), Content->GetAttribute(EBCAttribute::AttackPower), 14.00f);
	TestEqual(TEXT("职业等级根据经验更新"), Content->GetProfessionLevel(Profession), 2);
	Learn.Count = -1;
	Apply(Unit, {Learn}, EBCApplyPolicy::Instant, A);
	TestEqual(TEXT("移除职业撤销职业属性"), Content->GetAttribute(EBCAttribute::AttackPower), 10.00f);

	ABCCharacter* BagUnit = Fixture.Spawn(2, FVector(1000.00f, 0.00f, 0.00f));
	UBCItemDefinition* Sword = NewObject<UBCItemDefinition>(BagUnit);
	Sword->Id = TEXT("Sword"); Sword->EquipmentSlot = EBCEquipmentSlot::MainHand;
	UBCItemDefinition* Shield = NewObject<UBCItemDefinition>(BagUnit);
	Shield->Id = TEXT("Shield"); Shield->EquipmentSlot = EBCEquipmentSlot::OffHand;
	UBCItemDefinition* GreatSword = NewObject<UBCItemDefinition>(BagUnit);
	GreatSword->Id = TEXT("GreatSword"); GreatSword->EquipmentSlot = EBCEquipmentSlot::MainHand; GreatSword->bTwoHanded = true;
	GreatSword->EquippedEntries = {Attribute(EBCAttribute::AttackPower, 10.00f), Skill};
	UBCItemDefinition* Filler = NewObject<UBCItemDefinition>(BagUnit);
	Filler->Id = TEXT("Filler"); Filler->MaxStack = 1;
	Apply(BagUnit, {ItemEntry(Sword, 1), ItemEntry(Shield, 1)}, EBCApplyPolicy::Instant, A);
	BagUnit->GetContent()->EquipItem(Instance(BagUnit, Sword));
	BagUnit->GetContent()->EquipItem(Instance(BagUnit, Shield));
	Apply(BagUnit, {ItemEntry(GreatSword, 1), ItemEntry(Filler, 1)}, EBCApplyPolicy::Instant, A);
	TestFalse(TEXT("双手交换容量不足整体拒绝"), BagUnit->GetContent()->EquipItem(Instance(BagUnit, GreatSword)).bSuccess);
	TestEqual(TEXT("交换失败保留主手"), BagUnit->GetContent()->GetEquippedInstance(EBCEquipmentSlot::MainHand), Instance(BagUnit, Sword));
	TestEqual(TEXT("交换失败保留副手"), BagUnit->GetContent()->GetEquippedInstance(EBCEquipmentSlot::OffHand), Instance(BagUnit, Shield));
	FBCGameplayEntry Hurt = Period;
	Hurt.Resource = EBCResource::Health; Hurt.Magnitude = -10.00f;
	TestFalse(TEXT("效果包后项失败回滚前项"), Apply(BagUnit, {Hurt, ItemEntry(Filler, 1)}, EBCApplyPolicy::Instant, A).bSuccess);
	TestEqual(TEXT("失败包没有扣血"), BagUnit->GetContent()->GetResource(EBCResource::Health), 100.00f);
	Apply(BagUnit, {ItemEntry(Filler, -1)}, EBCApplyPolicy::Instant, A);
	TestTrue(TEXT("有空间后双手交换成功"), BagUnit->GetContent()->EquipItem(Instance(BagUnit, GreatSword)).bSuccess);
	TestEqual(TEXT("穿戴计算属性"), BagUnit->GetContent()->GetAttribute(EBCAttribute::AttackPower), 20.00f);
	TestTrue(TEXT("装备授予技能"), BagUnit->GetContent()->HasSkill(SharedSkill));
	Apply(BagUnit, {ItemEntry(Sword, -1)}, EBCApplyPolicy::Instant, A);
	TestTrue(TEXT("有空间后卸装成功"), BagUnit->GetContent()->Unequip(EBCEquipmentSlot::MainHand).bSuccess);
	TestEqual(TEXT("卸装撤销准确来源属性"), BagUnit->GetContent()->GetAttribute(EBCAttribute::AttackPower), 10.00f);
	TestFalse(TEXT("卸装撤销装备授予技能"), BagUnit->GetContent()->HasSkill(SharedSkill));
	TestTrue(TEXT("存在可查询溯源记录"), Effects->GetHistory().Num() > 0);
	return true;
}

/** 验证施法身份、取消、伤害结算、死亡及交互版本与距离边界。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBCCombatInteractionTest, "BraveContinent.CharacterSystem.CombatInteraction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBCCombatInteractionTest::RunTest(const FString& Parameters)
{
	FBCSystemTestWorld Fixture;
	ABCCharacter* Caster = Fixture.Spawn();
	ABCCharacter* Target = Fixture.Spawn(20, FVector(150.00f, 0.00f, 0.00f));
	Target->TeamId = 1;
	const FBCEffectSource Source = UBCCharacterEffectComponent::MakeSource(EBCSourceKind::Skill, TEXT("测试"), Caster);
	UBCSkillDefinition* Skill = NewObject<UBCSkillDefinition>(Caster);
	Skill->Id = TEXT("Strike"); Skill->bRequireReleaseNotify = true; Skill->CastSeconds = 0.10f; Skill->CooldownSeconds = 0.00f;
	FBCGameplayEntry Grant;
	Grant.Type = EBCEntryType::Skill; Grant.Skill = Skill;
	Apply(Caster, {Grant}, EBCApplyPolicy::Persistent, Source);
	Apply(Target, {Attribute(EBCAttribute::Armor, 10.00f), Attribute(EBCAttribute::MaxShield, 2.00f)}, EBCApplyPolicy::Persistent, Source);
	FBCGameplayEntry Shield;
	Shield.Type = EBCEntryType::Resource; Shield.Resource = EBCResource::Shield; Shield.Magnitude = 2.00f;
	Apply(Target, {Shield}, EBCApplyPolicy::Instant, Source);
	const FBCOperationResult Cast = Caster->GetAttack()->TryStartSkill(Skill, Target);
	TestTrue(TEXT("开始有效施法"), Cast.bSuccess);
	TestFalse(TEXT("提前通知被拒绝"), Caster->GetAttack()->NotifySkillRelease(Cast.Handle).bSuccess);
	Caster->GetAttack()->TickComponent(0.10f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("正确身份生效"), Caster->GetAttack()->NotifySkillRelease(Cast.Handle).bSuccess);
	TestEqual(TEXT("护甲按十乘十除以二十减伤"), Caster->GetAttack()->LastDamage.MitigatedDamage, 5.00f);
	TestEqual(TEXT("护盾先吸收两点"), Target->GetContent()->GetResource(EBCResource::Shield), 0.00f);
	TestEqual(TEXT("剩余三点扣生命"), Target->GetContent()->GetResource(EBCResource::Health), 97.00f);
	TestFalse(TEXT("重复通知不再扣血"), Caster->GetAttack()->NotifySkillRelease(Cast.Handle).bSuccess);
	const FBCOperationResult Canceled = Caster->GetAttack()->TryStartSkill(Skill, Target);
	Caster->GetAttack()->CancelCast();
	Caster->GetAttack()->TickComponent(0.20f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("取消后的迟到通知无效"), Caster->GetAttack()->NotifySkillRelease(Canceled.Handle).bSuccess);
	Caster->GetAttack()->TryStartSkill(Skill, Target);
	Caster->GetEffects()->RevokeSource(Source.SourceId);
	TestFalse(TEXT("技能来源消失立即取消施法"), Caster->GetAttack()->GetCurrentCastId().IsValid());
	FBCGameplayEntry Fatal = Shield; Fatal.Resource = EBCResource::Health; Fatal.Magnitude = -1000.00f;
	Apply(Target, {Fatal}, EBCApplyPolicy::Instant, Source);
	TestFalse(TEXT("生命归零死亡"), Target->GetContent()->IsAlive());
	TestEqual(TEXT("死亡关闭运动"), Target->GetCharacterMovement()->MovementMode, static_cast<uint8>(MOVE_None));
	Target->GetAttributes()->ResetResources();
	TestTrue(TEXT("显式复位恢复生命"), Target->GetContent()->IsAlive());
	TestEqual(TEXT("复位恢复行走"), Target->GetCharacterMovement()->MovementMode, static_cast<uint8>(MOVE_Walking));

	ABCInteractionActor* Provider = Fixture.World->SpawnActor<ABCInteractionActor>();
	Provider->DispatchBeginPlay();
	UBCItemDefinition* Gift = NewObject<UBCItemDefinition>(Provider); Gift->Id = TEXT("Gift");
	Provider->RewardEntries = {ItemEntry(Gift, 1)};
	Caster->GetInteraction()->RegisterCandidate(Provider);
	const auto Option = IBCInteractable::Execute_GetInteractionOption(Provider, Caster);
	TestFalse(TEXT("过期版本不能交互"), Caster->GetInteraction()->TryInteract(Provider, Option.Revision + 1).bSuccess);
	Caster->SetActorLocation(FVector(1000.00f, 0.00f, 0.00f));
	TestFalse(TEXT("离开范围不能交互"), Caster->GetInteraction()->TryInteract(Provider, Option.Revision).bSuccess);
	Caster->SetActorLocation(FVector::ZeroVector);
	// 独立测试世界未运行物理帧，手动模拟重新进入范围的通知。
	Caster->GetInteraction()->RegisterCandidate(Provider);
	const FBCInteractionOption CurrentOption = IBCInteractable::Execute_GetInteractionOption(Provider, Caster);
	AddInfo(FString::Printf(TEXT("交互诊断：角色%s 对象%s 存活%d 可用%d 距离%.2f米 范围%.2f米 版本%d/%d 候选%d 接口%d"),
		*Caster->GetActorLocation().ToString(), *Provider->GetActorLocation().ToString(), Caster->GetContent()->IsAlive(), CurrentOption.bAvailable,
		FVector::Distance(Caster->GetActorLocation(), Provider->GetActorLocation()) / 100.00f, CurrentOption.RangeMeters,
		CurrentOption.Revision, Option.Revision, Caster->GetInteraction()->GetOptions().Num(), Provider->GetClass()->ImplementsInterface(UBCInteractable::StaticClass())));
	const FBCOperationResult Interaction = Caster->GetInteraction()->TryInteract(Provider, Option.Revision);
	TestTrue(FString::Printf(TEXT("有效交互提交奖励：%s"), *Interaction.Message.ToString()), Interaction.bSuccess);
	TestFalse(TEXT("一次性奖励不能重复领取"), Caster->GetInteraction()->TryInteract(Provider, Option.Revision).bSuccess);
	TestEqual(TEXT("只得到一份奖励"), Caster->GetContent()->GetItemCount(Gift), 1);
	return true;
}
#endif
