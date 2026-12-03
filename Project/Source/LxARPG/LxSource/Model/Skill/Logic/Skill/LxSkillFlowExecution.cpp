#include "LxSkillFlowExecution.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRuneResource.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"
#include "LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillCastComponent.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectProcessComponent.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectTransferComponent.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxSource/Model/Skill/Logic/SkillUnit/LxEnergyBeamUnit.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxElementAbnormalAttachSkillUnitActor.h"
#include "LxSkill.h"
#include "LxSkillFeedbackSubsystem.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterLocomotionComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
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
	ToggleManaPerSecond = Source->FlowAsset->ToggleManaPerSecond;
	Worker = NewObject<ULxSkill>(this);
	Worker->CurrentCastContext = Source->CurrentCastContext;
	Worker->CurrentCastContext.SpawnTransform = Source->GetSkillSpawnTransform();
	Worker->CurrentCastContext.bOverrideSpawnTransform = true;
	Worker->CurrentCastContext.WorldContextObject = this;
	Worker->SkillEntryPackages = Source->FlowAsset->EntryPackages;
	if (auto* Character = Cast<ALxBaseCharacter>(Source->GetSkillCasterActor()))
	{
		WeaponVisual = Character->FindComponentByClass<ULxEquipmentVisualComponent>();
		if (WeaponVisual.IsValid()) SourceWeapon = WeaponVisual->GetMainWeapon();
		if (auto* Casting = Character->GetSkillCastComponent()) WeaponCastId = Casting->GetHeldAnimationCastId();
	}
	Worker->FlowSourceSkillId = Source->GetSkillIDTag();
	// 保留现有权威端词条投递链路，委托中的接收方仍由弱对象绑定保护。
	Worker->OnSkillHitEntriesReady = Source->OnSkillHitEntriesReady;
	Worker->OnPersistentSkillHitEntriesReady = Source->OnPersistentSkillHitEntriesReady;
	Worker->OnSkillEffectsRemoved = Source->OnSkillEffectsRemoved;
	for (const ULxSkillFlowNode* Node : Source->FlowAsset->Nodes)
	{
		auto* Snapshot = DuplicateObject<ULxSkillFlowNode>(Node, this);
		// 运行时节点编译出的瞬态调度规则需要显式带入每次施放的快照。
		Snapshot->bUseFirstValidHit = Node->bUseFirstValidHit;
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
		if (!WeaponVisual.IsValid() || !WeaponVisual->IsBasicAttackSkill(Worker->GetSkillIDTag()))
			ULxGameplayAudioComponent::Emit(Caster, ELxGameplaySound::Cast);
		FeedbackSystem = GetWorld()->GetSubsystem<ULxSkillFeedbackSubsystem>();
		if (auto* System = FeedbackSystem.Get())
			FeedbackId = System->BeginCast(Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor()), Worker->GetSkillIDTag());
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
	if ((Event == ELxSkillFlowEvent::Cancel || Event == ELxSkillFlowEvent::ReleaseEnd)
		&& WeaponVisual.IsValid() && WeaponVisual->OwnsWeaponWindow(this))
		WeaponVisual->CloseWeaponWindow(WeaponCastId, Event != ELxSkillFlowEvent::Cancel);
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
		const auto* Aim = Player ? Player->GetPlayerAimComponent() : nullptr;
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
	AActor* Caster = CastContext.CasterActor;
	auto* Companion = IsValid(Caster) && Caster->HasAuthority() ? Caster->FindComponentByClass<ULxCompanionComponent>() : nullptr;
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
			auto* Motion = Character->GetCharacterLocomotionComponent();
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
			auto* Attributes = Character->GetCharacterAttributeComponent();
			const auto* Values = Attributes ? Attributes->GetRuntimeAttributeSet() : nullptr;
			FLxResourceAttributeData Health;
			if (!Values || !Attributes->IsCharacterAlive() || !Values->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)) return;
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
			if (Character->GetCharacterEffectProcessComponent()->BuildOutgoingEffectPackage(Source, Character, Out))
				Character->GetCharacterEffectTransferComponent()->SendEffectPackageToTarget(Out, Character);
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
				if (Resource && Resource->Gather(Character, Node->Kind == ELxSkillFlowNodeKind::RuneMine, FMath::RoundToInt(Node->UtilityPower)))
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
	if (Node->Kind == ELxSkillFlowNodeKind::WeaponWindow)
	{
		if (!WeaponNodeId.IsValid() && WeaponVisual.IsValid() && SourceWeapon.IsValid()
			&& WeaponVisual->OpenWeaponWindow(this, WeaponCastId, Worker->GetSkillIDTag(), SourceWeapon.Get(), Node->WeaponWindowSeconds))
		{
			WeaponNodeId = Node->Id;
			bAttemptedHit = true;
		}
		return;
	}
	if (Node->IsFlightControl())
	{
		auto* Character = Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor());
		auto* Motion = Character ? Character->GetCharacterLocomotionComponent() : nullptr;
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
	if (auto* System = FeedbackSystem.Get(); System && !bPreparation)
	{
		for (AActor* Target : Result.HitTargets)
			System->SubmitTargetFeedback(FeedbackId, ELxEquipmentTrigger::Hit, Target);
	}
	if (Node.EntryPackageIndex != INDEX_NONE) Worker->ApplySkillEntryPackageByIndex(Result, Node.EntryPackageIndex);
	if (!Node.bUseFirstValidHit)
	{
		Enqueue(Node.Hit, Result, bPreparation);
		return;
	}
	if (Node.Hit.IsEmpty() || TriggeredFirstHitNodes.Contains(Node.Id)) return;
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
		Enqueue(Node.Hit, FirstHit, bPreparation);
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
		Source.DamageEffects.AddDefaulted_GetRef().DamageValue = WeaponDamage * Node->WeaponDamageScale;
		if (Caster->GetCharacterEffectProcessComponent()->BuildOutgoingEffectPackage(Source, Target, Out))
		{
			Out.ScaleOutgoingDamage(Worker->GetReleasePower());
			Out.Impact.Direction = Result.SourceToTargetDirections[0];
			Out.Impact.Point = Result.HitLocations[0];
			Out.Impact.Bone = Result.WeaponHitBone;
			Out.Impact.bHasPoint = true;
			for (auto& Effect : Out.DamageEffects) Effect.bBlocked = Result.bWeaponHitBlocked;
			Caster->GetCharacterEffectTransferComponent()->SendEffectPackageToTarget(Out, Target);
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
		auto* Attributes = Character ? Character->GetCharacterAttributeComponent() : nullptr;
		auto* Motion = Character ? Character->GetCharacterLocomotionComponent() : nullptr;
		auto* SourceItem = Cast<ULxSkillItem>(Worker->GetSkillCastContext().SourceObject);
		if ((SourceItem && !SourceItem->ItemIsValid()) || !Attributes || !Attributes->IsCharacterAlive()
			|| (bOwnsFlight && (!Motion || !Motion->GetFlightModule()->IsOwnedBy(this)))) StopToggle();
		else SettleToggleMana();
	}
	ProcessPendingTasks();
	if (RuneFlightEnd > 0.00)
	{
		auto* Caster = Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor());
		auto* Motion = IsValid(Caster) ? Caster->GetCharacterLocomotionComponent() : nullptr;
		if (Motion && Motion->GetFlightModule()->IsOwnedBy(this) && GetWorld()->GetTimeSeconds() < RuneFlightEnd) return;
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
	if (WeaponVisual.IsValid() && WeaponVisual->OwnsWeaponWindow(this))
		WeaponVisual->CloseWeaponWindow(WeaponCastId, false);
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


bool ALxSkillFlowExecution::StartToggle()
{
	if (!HasAuthority() || !Worker || bShuttingDown || bToggleActive) return false;
	auto* Character = Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor());
	auto* Attributes = Character ? Character->GetCharacterAttributeComponent() : nullptr;
	FLxResourceAttributeData Mana;
	if (!Attributes || !Attributes->IsCharacterAlive() || !Attributes->GetRuntimeAttributeSet()) return false;
	if (ToggleManaPerSecond > 0.00f && (!Attributes->GetRuntimeAttributeSet()->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana)
		|| Mana.Value < 0.01f)) return false;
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
	auto* Character = Worker ? Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor()) : nullptr;
	auto* Attributes = Character ? Character->GetCharacterAttributeComponent() : nullptr;
	if (!Attributes || !Attributes->IsCharacterAlive()) { StopToggle(false); return; }
	if (Due > 0.00f)
	{
		const float Paid = Attributes->SupplyManaForSkill(Due, Due);
		if (!bToggleActive) return;
		if (Paid + 0.0001f < Due) { StopToggle(false); return; }
	}
	FLxResourceAttributeData Mana;
	if (ToggleManaPerSecond > 0.00f && (!Attributes->GetRuntimeAttributeSet()
		|| !Attributes->GetRuntimeAttributeSet()->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana) || Mana.Value < 0.01f))
		StopToggle(false);
}

void ALxSkillFlowExecution::ReleaseOwnedFlight()
{
	if (auto* Character = Worker ? Cast<ALxBaseCharacter>(Worker->GetSkillCasterActor()) : nullptr)
		if (auto* Motion = Character->GetCharacterLocomotionComponent()) Motion->StopFlight(this);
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
