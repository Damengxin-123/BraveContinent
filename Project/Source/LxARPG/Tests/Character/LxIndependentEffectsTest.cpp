#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxEntryEffectDataModule.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 空参与者之间验证新效果模块的跨目标传递、来源撤销和伤害结算。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxIndependentEffectsTest, "BraveContinent.Character.IndependentEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxIndependentEffectsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("创建临时世界"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	/** 先创建数据端，战斗功能按需添加。 */
	auto Spawn = [World]()
	{
		auto* Actor = World->SpawnActor<AActor>();
		auto* T = NewObject<ULxCharacterDataTransactionComponent>(Actor);
		auto* Data = NewObject<ULxCharacterDataManagementComponent>(Actor);
		T->RegisterComponent();
		Data->RegisterComponent();
		Data->BaseComponentInitialize();
		return T;
	};
	auto* Source = Spawn();
	auto* Target = Spawn();
	auto* Combat = NewObject<ULxCharacterCombatManagementComponent>(Source->GetOwner());
	Combat->RegisterComponent();
	Combat->BaseComponentInitialize();
	TestTrue(TEXT("攻击者注册战斗管理"), Source->HasFeature(ELxCharacterFeature::CombatManagement));
	TestFalse(TEXT("承伤目标无需战斗管理"), Target->HasFeature(ELxCharacterFeature::CombatManagement));
	/** 经事务接口取得测试属性。 */
	auto Read = [Target](FGameplayTag Tag)
	{
		float Value = 0.00f;
		Target->QueryCharacterAttributeValue(Tag, Value);
		return Value;
	};

	FLxEffectPackage Aura;
	Aura.SourceContext.SourceType = ELxEffectPackageSource::Skill;
	Aura.SourceContext.SourceName = TEXT("测试光环");
	Aura.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	auto& Modifier = Aura.AttributeModifierEffects.AddDefaulted_GetRef();
	Modifier.AttributeIDTag = LxTag_Attribute_Action_CarryWeight;
	Modifier.ModifierValue = 12.00f;
	auto& State = Aura.StateChangeEffects.AddDefaulted_GetRef();
	State.StateCategoryTag = LxTag_CharacterState_Movement;
	State.StateTag = LxTag_CharacterState_Movement_Running;
	const float Before = Read(Modifier.AttributeIDTag);
	TestTrue(TEXT("传递混合常驻来源"), Source->SendEffectPackageToTarget(Aura, Target->GetOwner()));
	TestTrue(TEXT("状态和属性同时生效"), Target->HasStateTag(State.StateTag) && Read(Modifier.AttributeIDTag) == Before + 12.00f);
	Modifier.ModifierValue = 5.00f;
	Source->SendEffectPackageToTarget(Aura, Target->GetOwner());
	TestTrue(TEXT("同来源替换不叠加"), Target->GetCachedEffectPackageCount() == 1 && Read(Modifier.AttributeIDTag) == Before + 5.00f);
	TestTrue(TEXT("独立来源并存"), Target->ApplyOrUpdateCachedEffectPackage(TEXT("另一来源"), Aura)
		&& Target->GetCachedEffectPackageCount() == 2 && Read(Modifier.AttributeIDTag) == Before + 10.00f);
	FLxEffectPackage Leave;
	Leave.SourceContext = Aura.SourceContext;
	Source->SendEffectPackageToTarget(Leave, Target->GetOwner());
	TestTrue(TEXT("空包只撤回自己的贡献"), Target->HasStateTag(State.StateTag)
		&& Target->GetCachedEffectPackageCount() == 1 && Read(Modifier.AttributeIDTag) == Before + 5.00f);
	Target->ClearCachedEffectPackages();
	TestTrue(TEXT("清空缓存还原常驻结果"), Target->GetCachedEffectPackageCount() == 0
		&& !Target->HasStateTag(State.StateTag) && Read(Modifier.AttributeIDTag) == Before);

	FLxResourceAttributeModifier Change;
	Change.AttributeIDTag = LxTag_Attribute_Resource_Health;
	Change.Value = Change.ValueLimit = 100.00f;
	Target->ModifyResourceAttribute(Change);
	// 满魔时休眠，首次扣魔后按实际时间恢复，不得补算先前满值的空闲时间。
	const auto Mana = LxTag_Attribute_Resource_Mana.GetTag();
	Change.AttributeIDTag = Mana;
	Target->ModifyResourceAttribute(Change);
	FLxEffectPackage Regen;
	Regen.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
	auto& Rate = Regen.AttributeModifierEffects.AddDefaulted_GetRef();
	Rate.AttributeIDTag = Mana;
	Rate.ModifierTarget = ELxAttributeModifierTarget::ToRecoveryPerSecond;
	Rate.ModifierOperation = ELxAttributeModifierOperation::AddValue;
	Rate.ModifierValue = 10.00f;
	TestTrue(TEXT("资源恢复速率生效"), Source->SendEffectPackageToTarget(Regen, Target->GetOwner()));
	Target->StartRecovery();
	const float Full = Read(Mana);
	World->TimeSeconds += 2.00;
	TestTrue(TEXT("满值后第一次扣魔"), Target->TrySpendSkillMana(10.00f));
	World->TimeSeconds += 0.20;
	World->GetSubsystem<ULxWorldScheduler>()->Tick(0.20f);
	TestEqual(TEXT("仅结算消耗后的一个恢复片"), Read(Mana), Full - 8.00f);
	Target->StopRecovery();
	Change.AttributeIDTag = LxTag_Attribute_Resource_Shield;
	Change.Value = Change.ValueLimit = 10.00f;
	Target->ModifyResourceAttribute(Change);
	const auto Health = LxTag_Attribute_Resource_Health.GetTag();
	const auto Shield = LxTag_Attribute_Resource_Shield.GetTag();
	FLxEffectPackage Hit;
	Hit.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
	Hit.DamageEffects.AddDefaulted_GetRef().DamageValue = 25.00f;
	FLxEffectPackage Outgoing;
	TestTrue(TEXT("构建独立伤害输出"), Source->BuildOutgoingEffectPackage(Hit, Target->GetOwner(), Outgoing));
	FLxDamageReceiveResult Preview;
	TestTrue(TEXT("预览先盾后血"), Target->ReceiveIncomingEffectPackage(Outgoing, Preview, false)
		&& Preview.ShieldDamageValue == 10.00f && Preview.HealthDamageValue == 15.00f);
	TestTrue(TEXT("预览不扣资源或进入战斗"), Read(Health) == 100.00f && Read(Shield) == 10.00f && !Target->HasRecentCombatActivity());
	auto& Recovery = Outgoing.AttributeRecoveryEffects.AddDefaulted_GetRef();
	Recovery.AttributeIDTag = Health;
	Recovery.RecoveryValue = 3.00f;
	Source->SendEffectPackageToTargets(Outgoing, {Target->GetOwner(), nullptr, Target->GetOwner()});
	TestTrue(TEXT("重复目标只结算一次伤害与恢复"), Read(Shield) == 0.00f && Read(Health) == 88.00f);
	TestTrue(TEXT("双方进入战斗"), Target->HasRecentCombatActivity() && Source->HasRecentCombatActivity());
	Target->AddStateTag(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Invulnerable);
	Source->SendEffectPackageToTarget(Hit, Target->GetOwner());
	TestEqual(TEXT("无敌状态拦截伤害"), Read(Health), 88.00f);
	Target->RemoveStateTag(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Invulnerable);
	auto* Data = Target->GetOwner()->FindComponentByClass<ULxCharacterDataManagementComponent>();
	auto* Entries = FindObject<ULxEntryEffectDataModule>(Data, TEXT("角色词条生效模块"));
	if (!TestNotNull(TEXT("独立词条时钟"), Entries)) return false;
	Entries->StartPoison(Source->GetOwner());
	World->TimeSeconds += 1.00;
	Entries->ProcessDueEntries();
	TestEqual(TEXT("中毒通过传递和承伤流程扣除一次生命"), Read(Health), 85.00f);
	Target->ClearMonsterPoison();
	World->TimeSeconds += 1.00;
	Entries->ProcessDueEntries();
	TestEqual(TEXT("解毒后停止伤害"), Read(Health), 85.00f);
	TestFalse(TEXT("解毒撤回来源状态"), Target->HasStateTag(FGameplayTag::RequestGameplayTag(TEXT("角色状态.元素异常状态.中毒"))));
	Hit.DamageEffects[0].DamageValue = 100.00f;
	Source->SendEffectPackageToTarget(Hit, Target->GetOwner());
	TestFalse(TEXT("致命伤害接入独立生命周期"), Target->IsCharacterAlive());
	return true;
}
#endif
