#include "LxSkillFlowExecution.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedAttackModules.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRuneResource.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxSource/Model/Skill/Logic/SkillUnit/LxEnergyBeamUnit.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxElementAbnormalAttachSkillUnitActor.h"
#include "LxSkill.h"
#include "LxSkillFeedbackSubsystem.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitGroup.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxStraightProjectileSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxDirectHitAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxContinuousRaySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxGroundBounceProjectileSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxLobProjectileSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxDurationAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxScalingAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxMeleeSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSingleRaySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxContinuousAttachEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxPeriodicAttachEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxContinuousAuraEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxPeriodicAuraEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSpawnEntitySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBarrierSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxMarkerSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSummonCreatureSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxTriggerSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Visual/LxSkillVisualComponent.h"

ALxSkillFlowExecution::ALxSkillFlowExecution()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
}

bool ALxSkillFlowExecution::Initialize(ULxSkill* Source)
{
	if (!Source || !Source->FlowAsset) return false;
	FText Error;
	if (!Source->FlowAsset->Validate(Error))
	{
		UE_LOG(LogTemp, Error, TEXT("技能流程无法运行：%s"), *Error.ToString());
		return false;
	}
	CombatTransaction = Cast<ULxCharacterDataTransactionComponent>(Source->GetSkillWorldContextObject());
	if (!CombatTransaction.IsValid())
		if (auto* Caster = Source->GetSkillCasterActor())
			CombatTransaction = Caster->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	bTransactionCast = CombatTransaction.IsValid();
	ToggleManaPerSecond = Source->FlowAsset->ToggleManaPerSecond;
	const auto* Player = Cast<ALxPlayerCharacter>(Source->GetSkillCasterActor());
	if (Player && ToggleManaPerSecond > 0.00f && Source->FlowAsset->Nodes.ContainsByPredicate([](const ULxSkillFlowNode* Node)
		{ return Node && Node->Kind == ELxSkillFlowNodeKind::StartFlight; }))
	{
		// 妖精的自然飞行减耗与微风使者的职业效果只影响飞行维持。
		if (Player->GetCharacterRace() == ELxCharacterRaceType::Fairy) ToggleManaPerSecond *= 0.50f;
		const FGameplayTag Breeze = FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.元素使.自然微风使者"), false);
		if (Breeze.IsValid() && CombatTransaction.IsValid() && CombatTransaction->HasProfession(Breeze)) ToggleManaPerSecond *= 0.80f;
	}
	Worker = NewObject<ULxSkill>(this);
	Worker->CurrentCastContext = Source->CurrentCastContext;
	Worker->CurrentCastContext.SpawnTransform = Source->GetSkillSpawnTransform();
	Worker->CurrentCastContext.bOverrideSpawnTransform = true;
	Worker->CurrentCastContext.WorldContextObject = this;
	Worker->SkillEntryPackages = Source->FlowAsset->EntryPackages;
	if (CombatTransaction.IsValid()) SourceWeapon = CombatTransaction->GetMainWeapon();
	Worker->FlowSourceSkillId = Source->GetSkillIDTag();
	// 保留现有权威端词条投递链路，委托中的接收方仍由弱对象绑定保护。
	Worker->OnSkillHitEntriesReady = Source->OnSkillHitEntriesReady;
	Worker->OnPersistentSkillHitEntriesReady = Source->OnPersistentSkillHitEntriesReady;
	Worker->OnSkillEffectsRemoved = Source->OnSkillEffectsRemoved;
	for (const ULxSkillFlowNode* Node : Source->FlowAsset->Nodes)
	{
		auto* Snapshot = DuplicateObject<ULxSkillFlowNode>(Node, this);
		// 直接启动的旧技能图也以近战接触标记执行，沿用原始命中与结束出口。
		if (Snapshot->Kind == ELxSkillFlowNodeKind::WeaponWindow)
		{
			Snapshot->Kind = ELxSkillFlowNodeKind::Marker;
			Snapshot->MarkerClass = ALxManagedWeaponContact::StaticClass();
			Snapshot->Marker.LifeSpec.Duration = 0.00f;
			Snapshot->SpawnLocation = ELxSkillUnitResultSpawnLocationType::CasterLocation;
		}
		// 运行时节点编译出的瞬态调度规则需要显式带入每次施放的快照。
		Snapshot->bUseFirstValidHit = Node->bUseFirstValidHit;
		Snapshot->RunePerHitBranches = Node->RunePerHitBranches;
		Snapshot->RuneKnockbackMetersPerSecond = Node->RuneKnockbackMetersPerSecond;
		Snapshot->bRuneFreezeOnHit = Node->bRuneFreezeOnHit;
		Snapshot->bRuneImpactBurst = Node->bRuneImpactBurst;
		Snapshot->bEnhancedGather = Node->bEnhancedGather;
		Nodes.Add(Snapshot);
	}
	return true;
}

const ULxSkillFlowNode* ALxSkillFlowExecution::FindNode(const FGuid& Id) const
{
	for (const ULxSkillFlowNode* Node : Nodes) if (Node->Id == Id) return Node;
	return nullptr;
}

void ALxSkillFlowExecution::Enqueue(const TArray<FGuid>& Links, const FLxSkillUnitResult& Result, bool bManaChargePreparation)
{
	if (bShuttingDown) return;
	for (const FGuid& Id : Links)
	{
		FLxSkillFlowTask& Task = Pending.AddDefaulted_GetRef();
		Task.NodeId = Id;
		Task.Result = Result;
		Task.bManaChargePreparation = bManaChargePreparation;
	}
}

void ALxSkillFlowExecution::SendEvent(ELxSkillFlowEvent Event, float Power)
{
	if (!Worker || bShuttingDown) return;
	if (Event == ELxSkillFlowEvent::Cancel) bFeedbackCancelled = true;
	if (Event == ELxSkillFlowEvent::ChargeStart) bManaChargePreparationActive = true;
	// 持续技能从预备切换到生效时，仅关闭预备分支，不触发旧蓄力技能的正式释放入口。
	if (Event == ELxSkillFlowEvent::SustainStart) CompleteManaChargePreparation();
	const bool bEndsControl = Event == ELxSkillFlowEvent::ReleaseEnd || Event == ELxSkillFlowEvent::Cancel
		|| Event == ELxSkillFlowEvent::ChargeEnd || Event == ELxSkillFlowEvent::Direct || Event == ELxSkillFlowEvent::ToggleOff;
	if (!bControlOpen && bEndsControl) return;
	// 只在正式释放时开启窗口；同一流程的后续阶段不能延长或重开窗口。
	if (!FeedbackId.IsValid() && (Event == ELxSkillFlowEvent::Direct || Event == ELxSkillFlowEvent::ChargeEnd
		|| Event == ELxSkillFlowEvent::SustainStart || Event == ELxSkillFlowEvent::ToggleOn))
	{
		const AActor* Caster = Worker->GetSkillCasterActor();
		const bool bBasicAttack = CombatTransaction.IsValid() && CombatTransaction->IsBasicAttackSkill(Worker->GetSkillIDTag());
		if (!bBasicAttack)
			ULxGameplayAudioComponent::Emit(Caster, ELxGameplaySound::Cast);
		FeedbackSystem = GetWorld()->GetSubsystem<ULxSkillFeedbackSubsystem>();
		if (auto* System = FeedbackSystem.Get())
			FeedbackId = System->BeginCast(Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor()), Worker->GetSkillIDTag(), !bBasicAttack, bTransactionCast);
		if (bShuttingDown) return;
	}
	if (Event == ELxSkillFlowEvent::Direct || Event == ELxSkillFlowEvent::ChargeEnd)
		Worker->ReleasePower = FMath::Clamp(Power, 0.0f, 1.0f);
	if (bEndsControl)
	{
		bControlOpen = false;
		bManaChargePreparationActive = false;
		// 先关闭维持入口，再发通知，防止结束回调重新创建维持单元。
		for (ULxSkillUnitGroup* Group : GetActiveGroups())
		{
			const FGuid* Id = Groups.Find(Group);
			const ULxSkillFlowNode* Node = Id ? FindNode(*Id) : nullptr;
			if (Node && Node->Lifetime == ELxSkillFlowLifetime::Maintained)
			{
				if (Event == ELxSkillFlowEvent::Cancel) Group->CancelSkillUnits();
				else Group->StopSkillUnits();
			}
		}
	}
	for (const ULxSkillFlowNode* Node : Nodes)
	{
		if (Node->Kind != ELxSkillFlowNodeKind::Event || Node->Event != Event) continue;
		for (const FGuid& NextId : Node->Next)
		{
			const auto* NextNode = FindNode(NextId);
			FLxSkillFlowTask Task;
			Task.NodeId = NextId;
			Task.bManaChargePreparation = Event == ELxSkillFlowEvent::ChargeStart;
			// 动画通知可能在同一帧跨过起止两点，入口的碰撞窗口必须同步启用。
			if (NextNode && NextNode->Kind == ELxSkillFlowNodeKind::WeaponWindow) Execute(Task);
			else Pending.Add(Task);
		}
	}
}

void ALxSkillFlowExecution::CompleteManaChargePreparation()
{
	bManaChargePreparationActive = false;
	for (ULxSkillUnitGroup* Group : GetActiveGroups())
	{
		if (!ManaChargePreparationGroups.Contains(Group)) continue;
		const FGuid* Id = Groups.Find(Group);
		const ULxSkillFlowNode* Node = Id ? FindNode(*Id) : nullptr;
		if (Node && Node->Lifetime == ELxSkillFlowLifetime::Maintained) Group->StopSkillUnits();
	}
}

void ALxSkillFlowExecution::UpdateGroupManaChargeVisuals(ULxSkillUnitGroup* Group)
{
	const FGuid* Id = Groups.Find(Group);
	const ULxSkillFlowNode* Node = Id ? FindNode(*Id) : nullptr;
	if (!Node || Node->Lifetime != ELxSkillFlowLifetime::Maintained || !ManaChargePreparationGroups.Contains(Group)) return;
	for (ALxSkillUnitActor* Unit : Group->GetSkillUnits())
	{
		if (!IsValid(Unit)) continue;
		TInlineComponentArray<ULxSkillVisualComponent*> Visuals(Unit);
		for (ULxSkillVisualComponent* Visual : Visuals) Visual->SetManaChargeProgress(ManaChargeProgress);
	}
}

void ALxSkillFlowExecution::UpdateManaChargeProgress(float Progress)
{
	ManaChargeProgress = FMath::IsFinite(Progress) ? FMath::Clamp(Progress, 0.00f, 1.00f) : 0.00f;
	if (!bManaChargePreparationActive) return;
	for (ULxSkillUnitGroup* Group : GetActiveGroups()) UpdateGroupManaChargeVisuals(Group);
}

void ALxSkillFlowExecution::CaptureReleaseTarget(const FLxSkillCastContext& Context)
{
	if (!Worker) return;
	Worker->CurrentCastContext.TargetActor = Context.TargetActor;
	Worker->CurrentCastContext.AimLocation = Context.AimLocation;
	Worker->CurrentCastContext.bHasAimLocation = Context.bHasAimLocation;
	// 无显式目标的技能物品同样锁定释放瞬间的准星；后续阶段不重新选敌。
	if (!Context.TargetActor && !Context.bHasAimLocation &&
		Nodes.ContainsByPredicate([](const ULxSkillFlowNode* Node)
		{
			return Node && (Node->Kind == ELxSkillFlowNodeKind::EnergyBeam
				|| Node->UsesMonsterTarget() || Node->RequiresSummonTarget() || Node->RequiresSummonLocation());
		}))
	{
		const auto* Player = Cast<ALxPlayerCharacter>(Context.CasterActor);
		const auto* Aim = Player ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		FLxPlayerAimResult Result;
		if (Aim && Aim->CalculateAimResult(Result))
		{
			Aim->ResolveMonsterSkillAim(Result, Nodes);
			Worker->CurrentCastContext.TargetActor = Result.TargetActor;
			Worker->CurrentCastContext.AimLocation = Result.AimLocation;
			Worker->CurrentCastContext.bHasAimLocation = true;
		}
	}
}

void ALxSkillFlowExecution::UpdateAim(const FTransform& Transform)
{
	if (!bControlOpen || !Worker) return;
	Worker->CurrentCastContext.SpawnTransform = Transform;
	for (ULxSkillUnitGroup* Group : GetActiveGroups())
	{
		const FGuid* Id = Groups.Find(Group);
		const ULxSkillFlowNode* Node = Id ? FindNode(*Id) : nullptr;
		// 依附和光环由单元自己跟随目标或角色锚点，瞄准更新不能把它们移离挂接对象。
		if (Node && Node->Lifetime == ELxSkillFlowLifetime::Maintained
			&& Node->Kind != ELxSkillFlowNodeKind::ContinuousAttach && Node->Kind != ELxSkillFlowNodeKind::PeriodicAttach
			&& Node->Kind != ELxSkillFlowNodeKind::ElementAbnormalAttach
			&& Node->Kind != ELxSkillFlowNodeKind::ContinuousAura && Node->Kind != ELxSkillFlowNodeKind::PeriodicAura)
			Group->UpdateSkillUnitsTransform(Transform);
	}
}

/** 伙伴组件保有召唤物并校验指令。技能只在权威端传入本次命中或施法时的目标。 */
static bool ExecuteCompanionStage(const ULxSkillFlowNode& Node, const FLxSkillCastContext& CastContext,
	const FLxSkillUnitResult& Result)
{
	const auto* Player = Cast<ALxPlayerCharacter>(CastContext.CasterActor);
	auto* Companion = IsValid(Player) && Player->HasAuthority() ? Player->GetCompanionComponent() : nullptr;
	if (!Companion) return false;
	if (Node.Kind == ELxSkillFlowNodeKind::SummonCompanion)
		return Companion->Summon(Node.CompanionClass, Node.SummonLifetimeSeconds, Node.SummonTree) != nullptr;

	if (Node.UsesMonsterTarget())
	{
		// 命中链只处理实际命中的对象，不能把命中墙面改成操作准星后的角色。
		if (Result.ResultType == ELxSkillUnitResultType::Hit && Result.HitTargets.IsEmpty()) return false;
		auto* Monster = Cast<ALxAICharacter>(Result.HitTargets.IsEmpty() ? CastContext.TargetActor.Get() : Result.HitTargets[0].Get());
		if (!IsValid(Monster)) return false;
		return Node.Kind == ELxSkillFlowNodeKind::TameBeast
			? Companion->TameBeast(Monster, Node.CompanionRangeMeters)
			: Companion->RaiseMonster(Monster, Node.CompanionRangeMeters);
	}

	auto* Selected = Node.bCommandAll ? nullptr : Companion->GetSelectedSummon();
	if (!Node.bCommandAll && !IsValid(Selected)) return false;
	ALxBaseCharacter* Target = nullptr;
	FVector Destination = FVector::ZeroVector;
	const bool bUseLocation = Node.RequiresSummonLocation();
	if (Node.RequiresSummonTarget())
	{
		Target = Cast<ALxBaseCharacter>(Result.HitTargets.IsEmpty() ? CastContext.TargetActor.Get() : Result.HitTargets[0].Get());
		if (!IsValid(Target)) return false;
	}
	else if (bUseLocation)
	{
		if (!Result.HitLocations.IsEmpty()) Destination = Result.HitLocations[0];
		else if (!Result.HitTargetLocations.IsEmpty()) Destination = Result.HitTargetLocations[0];
		else if (!Result.InvalidLocations.IsEmpty()) Destination = Result.InvalidLocations[0];
		else if (CastContext.bHasAimLocation) Destination = CastContext.AimLocation;
		else if (IsValid(CastContext.TargetActor)) Destination = CastContext.TargetActor->GetActorLocation();
		else return false;
		if (Destination.ContainsNaN()) return false;
	}
	return Companion->CommandSummons(Node.SummonOrder, Selected, Target, Destination, bUseLocation) > 0;
}

void ALxSkillFlowExecution::Execute(const FLxSkillFlowTask& Task)
{
	const ULxSkillFlowNode* Node = FindNode(Task.NodeId);
	if (!Node || (Node->Lifetime == ELxSkillFlowLifetime::Maintained
		&& (!bControlOpen || (Task.bManaChargePreparation && !bManaChargePreparationActive)))) return;
	if (Node->IsCompanionControl())
	{
		if (ExecuteCompanionStage(*Node, Worker->CurrentCastContext, Task.Result))
			Enqueue(Node->Finished, Task.Result, Task.bManaChargePreparation);
		return;
	}
	if (Node->Kind >= ELxSkillFlowNodeKind::RuneFlight && Node->Kind <= ELxSkillFlowNodeKind::RuneHeal)
	{
		auto* Character = Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor());
		if (!Character || !Character->HasAuthority()) return;
		if (Node->Kind == ELxSkillFlowNodeKind::RuneFlight)
		{
			auto* Motion = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
			FLxCharacterFlightConfig Flight;
			Flight.Speed = Node->UtilityPower;
			if (Motion && Motion->TryStartFlight(Flight, this))
			{
				bOwnsFlight = true;
				RuneFlightEnd = GetWorld()->GetTimeSeconds() + Node->UtilitySeconds;
			}
		}
		else if (Node->Kind == ELxSkillFlowNodeKind::RuneHeal)
		{
			FLxResourceAttributeData Health;
				if (!CombatTransaction.IsValid() || !CombatTransaction->IsCharacterAlive()
					|| !CombatTransaction->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)) return;
			FLxEffectPackage Source, Out;
			Source.SourceContext.SourceType = ELxEffectPackageSource::Skill;
			Source.SourceContext.SourceActor = Character;
			Source.SourceContext.SourceObject = Worker;
			Source.SourceContext.SourceIDTag = Worker->GetSkillIDTag();
			Source.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
			auto& Recovery = Source.AttributeRecoveryEffects.AddDefaulted_GetRef();
			Recovery.AttributeIDTag = LxTag_Attribute_Resource_Health;
			Recovery.RecoveryOperation = ELxAttributeModifierOperation::AddValue;
			Recovery.RecoveryValue = Health.ValueLimit * FMath::Clamp(Node->UtilityPower, 0.00f, 1.00f);
				if (CombatTransaction->BuildOutgoingEffectPackage(Source, Character, Out))
					CombatTransaction->SendEffectPackageToTarget(Out, Character);
		}
		else if (Node->Kind == ELxSkillFlowNodeKind::RuneHaste)
			ULxSkillMovementRestriction::ApplyHaste(Character, Node->UtilityPower, Node->UtilitySeconds);
		else
		{
			const FTransform Anchor = Worker->GetSkillSpawnTransform();
			const FVector Start = Anchor.GetLocation();
			const FVector Direction = Task.Result.HitLocations.IsEmpty() ? Anchor.GetRotation().GetForwardVector()
				: (Task.Result.HitLocations[0] - Start).GetSafeNormal();
			FHitResult Hit;
			FCollisionQueryParams Query(SCENE_QUERY_STAT(RuneGather), true, Character);
			if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * Node->GatherReach * 100.00f, ECC_Visibility, Query))
			{
				auto* Resource = Cast<ALxRuneResource>(Hit.GetActor());
				if (Resource && Resource->Gather(Character, Node->Kind == ELxSkillFlowNodeKind::RuneMine,
					FMath::RoundToInt(Node->UtilityPower), Node->bEnhancedGather))
				{
					FLxSkillUnitResult Contact;
					Contact.bSuccess = true;
					Contact.ResultType = ELxSkillUnitResultType::Hit;
					Contact.HitLocations.Add(Hit.ImpactPoint);
					Contact.HitTargetLocations.Add(Hit.ImpactPoint);
					Contact.bInheritHitRotation = true;
					Contact.EndRotation = Direction.Rotation();
					Enqueue(Node->Hit, Contact);
				}
			}
		}
		return;
	}
	if (Node->IsFlightControl())
	{
		auto* Character = Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor());
		auto* Motion = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		if (!Motion) { if (bToggleActive) StopToggle(false); return; }
		if (Node->Kind == ELxSkillFlowNodeKind::StartFlight)
		{
			if (!bToggleActive || !Motion->TryStartFlight(Node->FlightConfig, this))
			{ if (bToggleActive) StopToggle(false); return; }
			bOwnsFlight = true;
		}
		else Motion->StopFlight(this);
		Enqueue(Node->Finished, Task.Result);
		return;
	}
	ULxSkillUnitGroup* Group = nullptr;
	switch (Node->Kind)
	{
	case ELxSkillFlowNodeKind::EnergyBeam:
		Group = Worker->CreateEnergyBeam(Task.Result, Node->EnergyBeamClass, Node->EnergyBeam, false);
		break;
	case ELxSkillFlowNodeKind::Projectile:
		Group = Worker->CreateStraightProjectileUnits(Task.Result, Node->ProjectileClass, Node->Projectile,
			Node->TargetFilter, Node->HitLimit, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::Area:
		Group = Worker->CreateDirectHitAreaEffects(Task.Result, Node->AreaClass, Node->Area, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::Ray:
		Group = Worker->CreateContinuousRayEffectUnit(Task.Result, Node->RayClass, Node->Ray, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::GroundBounce:
		Group = Worker->CreateGroundBounceProjectileUnits(Task.Result, Node->GroundBounceClass, Node->GroundBounce, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::Lob:
		Group = Worker->CreateLobProjectileUnits(Task.Result, Node->LobClass, Node->Lob, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::DurationArea:
		Group = Worker->CreateDurationAreaEffects(Task.Result, Node->DurationAreaClass, Node->DurationArea, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::ScalingArea:
		Group = Worker->CreateScalingAreaEffects(Task.Result, Node->ScalingAreaClass, Node->ScalingArea, Node->TargetFilter, Node->HitLimit, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::Melee:
		Group = Worker->CreateMeleeEffect(Node->MeleeClass, Node->Melee, false);
		break;
	case ELxSkillFlowNodeKind::SingleRay:
		Group = Worker->CreateSingleRayEffectUnits(Task.Result, Node->SingleRayClass, Node->SingleRay, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::ContinuousAttach:
		Group = Worker->CreateContinuousAttachEffects(Task.Result, Node->ContinuousAttachClass, Node->ContinuousAttach, false);
		break;
	case ELxSkillFlowNodeKind::ElementAbnormalAttach:
		Group = Worker->CreateElementAbnormalAttachEffects(Task.Result, Node->ElementAbnormalAttachClass, Node->ElementAbnormalAttach, false);
		break;
	case ELxSkillFlowNodeKind::PeriodicAttach:
		Group = Worker->CreatePeriodicAttachEffects(Task.Result, Node->PeriodicAttachClass, Node->PeriodicAttach, false);
		break;
	case ELxSkillFlowNodeKind::ContinuousAura:
		Group = Worker->CreateContinuousAuraEffectUnit(Node->ContinuousAuraClass, Node->ContinuousAura, Node->AuraRange, false);
		break;
	case ELxSkillFlowNodeKind::PeriodicAura:
		Group = Worker->CreatePeriodicAuraEffectUnit(Node->PeriodicAuraClass, Node->PeriodicAura, Node->AuraRange, false);
		break;
	case ELxSkillFlowNodeKind::SpawnEntity:
		Group = Worker->CreateSpawnEntityUnits(Task.Result, Node->SpawnEntityClass, Node->SpawnEntity, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::Barrier:
		Group = Worker->CreateSpawnEntityUnits(Task.Result, Node->BarrierClass ? Node->BarrierClass.Get() : ALxBarrierSkillUnitActor::StaticClass(), Node->Barrier, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::Marker:
		Group = Worker->CreateSpawnEntityUnits(Task.Result, Node->MarkerClass ? Node->MarkerClass.Get() : ALxMarkerSkillUnitActor::StaticClass(), Node->Marker, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::SummonCreature:
		Group = Worker->CreateSpawnEntityUnits(Task.Result, Node->SummonCreatureClass ? Node->SummonCreatureClass.Get() : ALxSummonCreatureSkillUnitActor::StaticClass(), Node->SummonCreature, Node->SpawnLocation, false);
		break;
	case ELxSkillFlowNodeKind::Trigger:
		Group = Worker->CreateTriggerUnits(Task.Result, Node->TriggerClass, Node->Trigger, Node->SpawnLocation, false);
		break;
	default: return;
	}
	if (!Group) return;
	if (!Task.bManaChargePreparation)
	{
		const AActor* Caster = Worker->GetSkillCasterActor();
		switch (Node->Kind)
		{
		case ELxSkillFlowNodeKind::Melee:
			ULxGameplayAudioComponent::Emit(Caster, ELxGameplaySound::Swing);
			break;
		case ELxSkillFlowNodeKind::Projectile:
		case ELxSkillFlowNodeKind::GroundBounce:
		case ELxSkillFlowNodeKind::Lob:
			ULxGameplayAudioComponent::Emit(Caster, ELxGameplaySound::Projectile);
			break;
		case ELxSkillFlowNodeKind::EnergyBeam:
		case ELxSkillFlowNodeKind::Ray:
		case ELxSkillFlowNodeKind::SingleRay:
			ULxGameplayAudioComponent::Emit(Caster, ELxGameplaySound::Beam);
			break;
		case ELxSkillFlowNodeKind::Area:
		case ELxSkillFlowNodeKind::DurationArea:
		case ELxSkillFlowNodeKind::ScalingArea:
			for (const ALxSkillUnitActor* Unit : Group->GetSkillUnits())
			{
				if (!IsValid(Unit)) continue;
				ULxGameplayAudioComponent::EmitAt(Caster, ELxGameplaySound::Burst, Unit->GetActorLocation());
				break;
			}
			break;
		default:
			break;
		}
	}
	if (Node->bOverrideTargetRules)
	{
		for (ALxSkillUnitActor* Unit : Group->GetSkillUnits())
			if (IsValid(Unit)) Unit->SetTargetRules(Node->TargetFilter, Node->HitLimit);
	}
	// 本次流程负责结束后的缓存清理，避免原缓存监听先清空结果与其他事件。
	Group->OnSkillUnitGroupFinished.RemoveAll(Worker);
	Groups.Add(Group, Node->Id);
	if (Task.bManaChargePreparation) ManaChargePreparationGroups.Add(Group);
	UpdateGroupManaChargeVisuals(Group);
	Group->OnSkillUnitGroupHit.AddDynamic(this, &ALxSkillFlowExecution::OnHit);
	Group->OnSkillUnitGroupFinished.AddUObject(this, &ALxSkillFlowExecution::OnFinished);
	if (!Task.bManaChargePreparation && Node->Kind != ELxSkillFlowNodeKind::Barrier
		&& Node->Kind != ELxSkillFlowNodeKind::Marker && Node->Kind != ELxSkillFlowNodeKind::SpawnEntity)
		bAttemptedHit = true;
	Group->ActivateSkillUnits();
}

void ALxSkillFlowExecution::OnHit(ULxSkillUnitGroup* Group, const FLxSkillUnitResult& Result)
{
	const FGuid* Id = Groups.Find(Group);
	const ULxSkillFlowNode* Node = Id ? FindNode(*Id) : nullptr;
	if (Node && !bShuttingDown) DispatchNodeHit(*Node, Result, ManaChargePreparationGroups.Contains(Group));
}

void ALxSkillFlowExecution::DispatchNodeHit(const ULxSkillFlowNode& Node, const FLxSkillUnitResult& Result, bool bPreparation)
{
	if (Node.bRuneImpactBurst && HasAuthority() && !bPreparation && Result.HitTargets.ContainsByPredicate([](const AActor* Target)
	{
		return Target && Target->ActorHasTag(TEXT("符文爆裂演示"));
	}))
	{
			if (CombatTransaction.IsValid()) CombatTransaction->RecordItemUse(FGameplayTag::RequestGameplayTag(TEXT("物品.技能.符文爆裂演示"), false));
	}
	if (auto* System = FeedbackSystem.Get(); System && !bPreparation)
	{
		for (AActor* Target : Result.HitTargets)
			System->SubmitTargetFeedback(FeedbackId, ELxEquipmentTrigger::Hit, Target);
	}
	if (Node.EntryPackageIndex != INDEX_NONE) Worker->ApplySkillEntryPackageByIndex(Result, Node.EntryPackageIndex);
	if (HasAuthority() && !bPreparation && (Node.RuneKnockbackMetersPerSecond > 0.00f || Node.bRuneFreezeOnHit))
	{
		const auto* Unit = Cast<AActor>(Result.SourceUnit);
		const FVector Origin = Unit ? Unit->GetActorLocation() : Worker->GetSkillSpawnTransform().GetLocation();
		for (AActor* Actor : Result.HitTargets)
		{
			auto* Target = Cast<ALxBaseCharacter>(Actor);
			if (!Target) continue;
				auto* T = Target->FindComponentByClass<ULxCharacterDataTransactionComponent>();
				if (!T || !T->IsCharacterAlive() || T->HasStateTag(LxTag_CharacterState_Combat_Invulnerable)) continue;
			if (Node.bRuneFreezeOnHit) ULxSkillMovementRestriction::Apply(Target, true);
			if (Node.RuneKnockbackMetersPerSecond > 0.00f)
			{
				const FVector Direction = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
				T->LaunchByVelocity(Direction * Node.RuneKnockbackMetersPerSecond + FVector(0.00, 0.00, 1.20));
			}
		}
	}
	if (!Node.bUseFirstValidHit)
	{
		Enqueue(Node.Hit, Result, bPreparation);
		return;
	}
	TArray<FGuid> FirstHitLinks = Node.Hit;
	Enqueue(Node.RunePerHitBranches, Result, bPreparation);
	for (const FGuid& Branch : Node.RunePerHitBranches) FirstHitLinks.Remove(Branch);
	if (FirstHitLinks.IsEmpty() || TriggeredFirstHitNodes.Contains(Node.Id)) return;
	for (int32 Index = 0; Index < Result.HitTargets.Num(); ++Index)
	{
		const AActor* Target = Result.HitTargets[Index];
		// 命中伤害可使目标进入死亡状态，仍应在这次有效接触的位置展开下一段。
		if (!Target) continue;
		TriggeredFirstHitNodes.Add(Node.Id);
		FLxSkillUnitResult FirstHit;
		FirstHit.bSuccess = true;
		FirstHit.ResultType = ELxSkillUnitResultType::Hit;
		FirstHit.SourceUnit = Result.SourceUnit;
		FirstHit.bInheritHitRotation = true;
		const auto* SourceActor = Cast<AActor>(Result.SourceUnit);
		FirstHit.EndRotation = SourceActor ? SourceActor->GetActorRotation() : Result.EndRotation;
		FirstHit.HitTargets.Add(Result.HitTargets[Index]);
		FirstHit.HitTargetLocations.Add(Result.HitTargetLocations.IsValidIndex(Index)
			? Result.HitTargetLocations[Index] : Target->GetActorLocation());
		FirstHit.HitLocations.Add(Result.HitLocations.IsValidIndex(Index)
			? Result.HitLocations[Index] : FirstHit.HitTargetLocations[0]);
		Enqueue(FirstHitLinks, FirstHit, bPreparation);
		return;
	}
}

void ALxSkillFlowExecution::HandleWeaponHit(const FLxSkillUnitResult& Result, float WeaponDamage)
{
	const auto* Node = FindNode(WeaponNodeId);
	auto* Caster = Worker ? Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor()) : nullptr;
	if (!Node || !Caster || bShuttingDown || !SourceWeapon.IsValid() || Result.HitTargets.Num() != 1) return;
	AActor* Target = Result.HitTargets[0];
	if (Node->EntryPackageIndex == INDEX_NONE && WeaponDamage > 0.0f && Node->WeaponDamageScale > 0.0f)
	{
		FLxEffectPackage Source, Out;
		Source.SourceContext.SourceType = ELxEffectPackageSource::Equipment;
		Source.SourceContext.SourceActor = Caster;
		Source.SourceContext.SourceObject = SourceWeapon.Get();
		Source.SourceContext.SourceIDTag = Worker->GetSkillIDTag();
		Source.FeedbackFlow = this;
		Source.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
		auto& Damage = Source.DamageEffects.AddDefaulted_GetRef();
		Damage.DamageValue = WeaponDamage * Node->WeaponDamageScale;
		auto* Weapon = Cast<ULxEquipment>(Result.SourceUnit);
		const FName Item = Weapon ? Weapon->ItemIDTag().GetTagName() : NAME_None;
		if (Item == TEXT("物品.装备.钉头锤")) Damage.ArmorPenetration = 0.15f;
		float BackstabMultiplier = 1.00f;
		if (Item == TEXT("物品.装备.骨柄匕首"))
		{
			// 背刺由目标朝向与攻击者位置决定，和瞄准角度无关。
			const FVector ToCaster = (Caster->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
			if (FVector::DotProduct(Target->GetActorForwardVector().GetSafeNormal2D(), ToCaster) < -0.50)
				BackstabMultiplier = 1.25f;
		}
		if (Item == TEXT("物品.装备.武器.剑.单手剑.星耀长剑"))
		{
			const auto* Character = Cast<ALxBaseCharacter>(Target);
			const FGameplayTag Abyss = FGameplayTag::RequestGameplayTag(TEXT("目标种类.深渊"), false);
			if (Character && Abyss.IsValid() && Character->TargetKinds.HasTag(Abyss)) Damage.DamageValue *= 1.15f;
			auto& Steel = Damage.DamageValues.AddDefaulted_GetRef();
			Steel.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
			Steel.DamageValue = Damage.DamageValue;
			auto& Starlight = Damage.DamageValues.AddDefaulted_GetRef();
			Starlight.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.星辰伤害"));
			Starlight.DamageValue = Damage.DamageValue * 0.12f;
			Damage.DamageValue += Starlight.DamageValue;
		}
		else
		{
			// 与带元素分量的武器一样，物理伤害需要独立明细才能在无甲目标上结算。
			auto& Physical = Damage.DamageValues.AddDefaulted_GetRef();
			Physical.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
			Physical.DamageValue = Damage.DamageValue;
		}
		Damage.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
		if (CombatTransaction.IsValid() && CombatTransaction->BuildOutgoingEffectPackage(Source, Target, Out))
		{
			// 背刺放大整次武器命中的输出，护甲仍由承伤流程结算。
			Out.ScaleOutgoingDamage(Worker->GetReleasePower() * BackstabMultiplier);
			Out.Impact.Direction = Result.SourceToTargetDirections[0];
			Out.Impact.Point = Result.HitLocations[0];
			Out.Impact.Bone = Result.WeaponHitBone;
			Out.Impact.bHasPoint = true;
			for (auto& Effect : Out.DamageEffects) Effect.bBlocked = Result.bWeaponHitBlocked;
			const bool bHit = CombatTransaction->SendEffectPackageToTarget(Out, Target);
			if (bHit && !Result.bWeaponHitBlocked && !bHammerChainTriggered
				&& Item == TEXT("物品.装备.武器.战锤.雷鸣战锤")
				&& Source.SourceContext.SourceIDTag.GetTagName() == TEXT("物品.技能.碎岩重击"))
			{
				bHammerChainTriggered = true;
				ALxLightningRayUnit::EmitHammerChain(*Caster, Result);
			}
		}
	}
	DispatchNodeHit(*Node, Result, false);
}

void ALxSkillFlowExecution::FinishWeaponWindow(bool bCompleted, FVector EndLocation)
{
	const auto* Node = FindNode(WeaponNodeId);
	WeaponNodeId.Invalidate();
	if (!bCompleted || !Node || bShuttingDown) return;
	FLxSkillUnitResult End;
	End.bSuccess = true;
	End.EndLocation = EndLocation;
	End.InvalidLocations.Add(EndLocation);
	Enqueue(Node->Finished, End);
}

void ALxSkillFlowExecution::ReportCritical(AActor* Target)
{
	if (auto* System = FeedbackSystem.Get())
		System->SubmitTargetFeedback(FeedbackId, ELxEquipmentTrigger::Critical, Target);
}

void ALxSkillFlowExecution::OnFinished(ULxSkillUnitGroup* Group, const FLxSkillUnitResult& Result)
{
	const FGuid* Id = Groups.Find(Group);
	const ULxSkillFlowNode* Node = Id ? FindNode(*Id) : nullptr;
	if (Node) Enqueue(Node->Finished, Result, ManaChargePreparationGroups.Contains(Group));
	ManaChargePreparationGroups.Remove(Group);
	Groups.Remove(Group);
	Group->OnSkillUnitGroupHit.RemoveAll(this);
	Group->OnSkillUnitGroupFinished.RemoveAll(this);
	Worker->ReleaseSkillUnitGroup(Group);
}

TArray<ULxSkillUnitGroup*> ALxSkillFlowExecution::GetActiveGroups() const
{
	TArray<ULxSkillUnitGroup*> Result;
	for (const auto& Pair : Groups) if (IsValid(Pair.Key)) Result.Add(Pair.Key);
	return Result;
}

void ALxSkillFlowExecution::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Worker) { Destroy(); return; }
	if (bControlOpen && !IsValid(Worker->GetSkillCasterActor())) SendEvent(ELxSkillFlowEvent::Cancel);
	if (bToggleActive)
	{
		auto* Character = Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor());
		auto* Motion = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		auto* SourceItem = Cast<ULxSkillItem>(Worker->GetSkillCastContext().SourceObject);
		if ((SourceItem && !SourceItem->ItemIsValid()) || !CanMaintainToggle()
			|| (bOwnsFlight && (!Motion || !Motion->IsFlightOwnedBy(this)))) StopToggle();
		else SettleToggleMana();
	}
	ProcessPendingTasks();
	if (RuneFlightEnd > 0.00)
	{
		auto* Caster = Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor());
		auto* Motion = IsValid(Caster) ? Caster->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		if (Motion && Motion->IsFlightOwnedBy(this) && GetWorld()->GetTimeSeconds() < RuneFlightEnd) return;
		ReleaseOwnedFlight();
		RuneFlightEnd = 0.00;
	}
	if (!bControlOpen && Pending.IsEmpty() && Groups.IsEmpty() && !WeaponNodeId.IsValid())
	{
		if (auto* System = FeedbackSystem.Get())
			System->FinishCast(FeedbackId, bAttemptedHit && !bFeedbackCancelled);
		FeedbackSystem.Reset();
		Destroy();
	}
}

void ALxSkillFlowExecution::ProcessPendingTasks()
{
	// 限制每帧工作量；同步命中的后续节点也经过队列，不递归调用。
	for (int32 Count = 0; Count < 128 && !Pending.IsEmpty(); ++Count)
	{
		const FLxSkillFlowTask Task = Pending[0];
		Pending.RemoveAt(0);
		Execute(Task);
	}
}

void ALxSkillFlowExecution::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* System = FeedbackSystem.Get())
		System->FinishCast(FeedbackId, false);
	FeedbackSystem.Reset();
	if (bToggleActive)
	{
		bToggleActive = false;
		OnToggleStopped.Broadcast(this);
	}
	ReleaseOwnedFlight();
	bShuttingDown = true;
	for (ULxSkillUnitGroup* Group : GetActiveGroups())
	{
		Group->OnSkillUnitGroupHit.RemoveAll(this);
		Group->OnSkillUnitGroupFinished.RemoveAll(this);
	}
	Pending.Reset();
	Groups.Reset();
	ManaChargePreparationGroups.Reset();
	Super::EndPlay(Reason);
}


bool ALxSkillFlowExecution::CanMaintainToggle() const
{
	FLxResourceAttributeData Mana;
		return CombatTransaction.IsValid() && CombatTransaction->IsCharacterAlive()
			&& (ToggleManaPerSecond <= 0.00f || (CombatTransaction->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana) && Mana.Value >= 0.01f));
}

bool ALxSkillFlowExecution::StartToggle()
{
	if (!HasAuthority() || !Worker || bShuttingDown || bToggleActive) return false;
	if (!CanMaintainToggle()) return false;
	bToggleActive = true;
	LastToggleManaTime = GetWorld()->GetTimeSeconds();
	SendEvent(ELxSkillFlowEvent::ToggleOn);
	ProcessPendingTasks();
	return bToggleActive;
}

void ALxSkillFlowExecution::SettleToggleMana()
{
	if (!bToggleActive || bSettlingToggleMana || !GetWorld()) return;
	TGuardValue<bool> Guard(bSettlingToggleMana, true);
	const double Now = GetWorld()->GetTimeSeconds();
	const double RawCost = FMath::Max(0.00, Now - LastToggleManaTime) * ToggleManaPerSecond + ToggleManaRemainder;
	LastToggleManaTime = Now;
	const float Due = static_cast<float>(FMath::FloorToDouble(RawCost * 100.00 + 0.0001) / 100.00);
	ToggleManaRemainder = FMath::Max(0.00, RawCost - Due);
	if (!CanMaintainToggle()) { StopToggle(false); return; }
	if (Due > 0.00f)
	{
		const float Paid = CombatTransaction.IsValid() ? CombatTransaction->SupplyManaForSkill(Due, Due) : 0.00f;
		if (!bToggleActive) return;
		if (Paid + 0.0001f < Due) { StopToggle(false); return; }
	}
	if (!CanMaintainToggle()) StopToggle(false);
}

void ALxSkillFlowExecution::ReleaseOwnedFlight()
{
	if (auto* Character = Worker ? Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor()) : nullptr)
		if (auto* Motion = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()) Motion->StopFlight(this);
	bOwnsFlight = false;
}

void ALxSkillFlowExecution::StopToggle(bool bSettleMana)
{
	if (!bToggleActive) return;
	if (bSettleMana) SettleToggleMana();
	if (!bToggleActive) return;
	bToggleActive = false;
	// 关闭时取消尚未执行的开启分支，防止排队任务重新启用飞行。
	Pending.Reset();
	SendEvent(ELxSkillFlowEvent::ToggleOff);
	ProcessPendingTasks();
	ReleaseOwnedFlight();
	OnToggleStopped.Broadcast(this);
}
