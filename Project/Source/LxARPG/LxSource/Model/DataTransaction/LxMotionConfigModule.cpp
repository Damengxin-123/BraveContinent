#include "LxMotionConfigModule.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Animation/Nodes/LxAnimNode_ActionPlayer.h"
#include "UObject/UnrealType.h"
#include "LxMotionStateModule.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxManagedMovementModules.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimMontage.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Net/UnrealNetwork.h"

void ULxMotionConfigModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxMotionConfigModule, RuntimeSet);
	DOREPLIFETIME(ULxMotionConfigModule, Layers);
}

ULxCharacterMovementManagementComponent* ULxMotionConfigModule::Owner() const
{
	return CastChecked<ULxCharacterMovementManagementComponent>(GetOuter());
}

const USkeleton* ULxMotionConfigModule::Skeleton() const
{
	const auto* Character = Cast<ACharacter>(Owner()->GetOwner());
	const auto* Mesh = Character && Character->GetMesh() ? Character->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	return Mesh ? Mesh->GetSkeleton() : nullptr;
}

bool ULxMotionConfigModule::Supports(const UAnimationAsset* Asset) const
{
	return Asset && Asset->GetSkeleton() && Asset->GetSkeleton() == Skeleton()
		&& (Asset->IsA<UAnimSequenceBase>() || Asset->IsA<UBlendSpace>());
}

bool ULxMotionConfigModule::Compatible(const ULxMotionSet* Set, bool bStrict) const
{
	if (!Set || !Set->Skeleton || Set->Skeleton != Skeleton()) return false;
	if (Set->SharedGraph)
	{
		const auto* Graph = IAnimClassInterface::GetFromClass(Set->SharedGraph.Get());
		if (Set->SharedGraph->HasAnyClassFlags(CLASS_Abstract) || (Graph && Graph->GetTargetSkeleton() && Graph->GetTargetSkeleton() != Set->Skeleton))
			return false;
	}
	if (!bStrict) return true;
	for (auto* Clip : {Set->Walk.Get(), Set->Jog.Get(), Set->Sprint.Get(), Set->LeftTurn.Get(), Set->RightTurn.Get(),
		Set->BackWalk.Get(), Set->StrafeLeft.Get(), Set->StrafeRight.Get(), Set->ShieldIdle.Get(), Set->UnarmedGuard.Get()})
		if (Clip && !Supports(Clip)) return false;
	for (const auto& Pair : Set->BodyActions) if (Pair.Value && !Supports(Pair.Value)) return false;
	for (const auto& Pair : Set->Animations) if (Pair.Value && !Supports(Pair.Value)) return false;
	for (const auto& Rule : Set->Variants) if (Rule.Animation && !Supports(Rule.Animation)) return false;
	return true;
}

ULxMotionSet* ULxMotionConfigModule::Active() const
{
	if (Compatible(RuntimeSet)) return RuntimeSet;
	if (Compatible(Owner()->Animation->MotionSetOverride)) return Owner()->Animation->MotionSetOverride;
	const auto* Character = Cast<ALxBaseCharacter>(Owner()->GetOwner());
	return Character && Compatible(Character->MotionSet) ? Character->MotionSet.Get() : nullptr;
}

FLxMotionStyle ULxMotionConfigModule::Defaults(ELxCharacterMotionType Motion)
{
	FLxMotionStyle Style;
	using M = ELxCharacterMotionType;
	// 阵亡及休息由系统独占，所有角色共享这些排斥条件。
	if (Motion != M::Dead) Style.Excludes.AddTag(LxMotionRules::Tag(M::Dead));
	if (Motion != M::Rest && Motion != M::Dead && Motion != M::GetUp)
		Style.Excludes.AddTag(LxMotionRules::Tag(M::Rest));
	if (LxMotionRules::Channel(Motion) == ELxMotionChannel::Exclusive && Motion != M::Hurt)
	{
		Style.Layer = ELxMotionLayer::FullBody;
		Style.bDisablePoseCorrections = true;
	}
	if (Motion == M::Dead) { Style.BlendIn = 0.05f; Style.BlendOut = 0.00f; }
	if (LxMotionRules::Channel(Motion) == ELxMotionChannel::Posture)
	{
		Style.Layer = ELxMotionLayer::UpperBody;
		Style.bReceiveNotifies = false;
	}
	if (Motion == M::Aim || Motion == M::BowDraw)
	{
		Style.Layer = ELxMotionLayer::Additive;
		Style.bReceiveNotifies = false;
	}
	return Style;
}

FLxResolvedMotion ULxMotionConfigModule::Resolve(ELxCharacterMotionType Motion, FGameplayTag Skill, FGameplayTag Variant) const
{
	using M = ELxCharacterMotionType;
	FLxResolvedMotion Result;
	const auto* Base = Active();
	const auto* Actor = Owner()->GetOwner();
	auto* T = Owner()->GetTransaction();
	auto Tags = Owner()->States->Tags();
	if (Variant.IsValid()) Tags.AddTag(Variant);
	if (Motion != M::None) Tags.AddTag(LxMotionRules::Tag(Motion));
	if (T && T->HasFeature(ELxCharacterFeature::DataManagement))
	{
		FGameplayTagContainer Conditions;
		T->GetAllStateTags(Conditions);
		Tags.AppendTags(Conditions);
	}
	const auto DefaultsForMotion = Defaults(Motion);
	Result.Style = DefaultsForMotion;
	if (Base)
	{
		Result.MaxDepth = Base->OverrideDepth > 0 ? Base->OverrideDepth : (Base->Rules ? Base->Rules->MaxDepth : 4);
		if (Base->Rules)
			if (const auto* Custom = Base->Rules->Styles.Find(Motion)) Result.Style = *Custom;
		if (Result.Style.BranchBone.IsNone()) Result.Style.BranchBone = Base->UpperBodyBone;
	}
	/** 临时选择记录，不把角色相关数据写入共享资产。 */
	struct FCandidate
	{
		/** 当前覆盖资源。 */
		const ULxMotionSet* Set;
		/** 来源优先于同层排序。 */
		ELxMotionSource Source;
		/** 同层优先级。 */
		int32 Priority;
	};
	TArray<FCandidate,TInlineAllocator<8>> Candidates;
	// 同级同优先级时，运行中登记的覆盖在静态条目之前。
	for (const auto& Entry : Layers)
		if (Compatible(Entry.Set)) Candidates.Add({Entry.Set.Get(), Entry.Source, Entry.Priority});
	if (Base)
	{
		for (const auto& Entry : Base->Overrides)
		{
			if (!Entry.Match.IsValid() || !Entry.Set || Entry.Set == Base || !Compatible(Entry.Set)) continue;
			bool bMatches = false;
			switch (Entry.Source)
			{
			case ELxMotionSource::Character:
				if (const auto* C = Cast<ALxBaseCharacter>(Actor)) bMatches = C->GetCharacterIDTag().MatchesTag(Entry.Match);
				if (const auto* Player = Cast<ALxPlayerCharacter>(Actor))
					bMatches |= Player->GetCharacterConfigID().MatchesTag(Entry.Match);
				break;
			case ELxMotionSource::Equipment:
				bMatches = T && T->HasFeature(ELxCharacterFeature::Equipment) && T->HasEquippedItem(Entry.Match.GetTagName());
				break;
			case ELxMotionSource::Profession:
				bMatches = T && T->HasFeature(ELxCharacterFeature::Profession) && T->HasProfession(Entry.Match);
				break;
			case ELxMotionSource::Skill: bMatches = Skill.MatchesTag(Entry.Match); break;
			case ELxMotionSource::Temporary: bMatches = Tags.HasTag(Entry.Match); break;
			}
			if (bMatches) Candidates.Add({Entry.Set.Get(), Entry.Source, Entry.Priority});
		}
	}
	Candidates.StableSort([](const FCandidate& A, const FCandidate& B)
	{
		return A.Source == B.Source ? A.Priority > B.Priority : uint8(A.Source) > uint8(B.Source);
	});
	if (Base) Candidates.Add({Base, ELxMotionSource::Character, 0});
	for (const auto& Candidate : Candidates)
	{
		const auto* Set = Candidate.Set;
		const FLxMotionVariant* Best = nullptr;
		for (const auto& Rule : Set->Variants)
		{
			if (Rule.Motion != Motion || !Supports(Rule.Animation) || (Rule.Skill.IsValid() && Skill != Rule.Skill)
				|| !Tags.HasAll(Rule.RequiredStates) || Tags.HasAny(Rule.ExcludedStates)) continue;
			if (!Best || (Rule.Skill.IsValid() && !Best->Skill.IsValid())
				|| (Rule.Skill.IsValid() == Best->Skill.IsValid() && Rule.Priority > Best->Priority)) Best = &Rule;
		}
		UAnimationAsset* Asset = Best ? Best->Animation.Get() : Set->Animations.FindRef(Motion).Get();
		const bool bExplicit = Supports(Asset);
		bool bDirectional = false;
		if (!bExplicit)
		{
			Asset = Set->BodyActions.FindRef(Motion).Get();
			if (Motion == M::Idle && Set->ShieldIdle && T && T->IsCombatStanceActive() && T->HasMeleeWeapon() && T->HasShield())
				Asset = Set->ShieldIdle;
			else if (Motion == M::Move || Motion == M::MediumMove || Motion == M::Run)
			{
				const auto* Character = Cast<ACharacter>(Actor);
				const auto Local = Character ? Character->GetActorQuat().UnrotateVector(Character->GetVelocity()) : FVector::ZeroVector;
				UAnimSequence* Directional = nullptr;
				if (FMath::Abs(Local.Y) > FMath::Abs(Local.X)) Directional = Local.Y < 0.00 ? Set->StrafeLeft : Set->StrafeRight;
				else if (Local.X < 0.00) Directional = Set->BackWalk;
				if (Supports(Directional)) { Asset = Directional; bDirectional = true; }
				else Asset = Motion == M::Move ? Set->Walk.Get() : Motion == M::Run ? Set->Sprint.Get() : Set->Jog.Get();
			}
		}
		if (!Supports(Asset)) continue;
		Result.Asset = Asset;
		Result.Source = Set;
		Result.bExplicit = bExplicit || Set!=Base;
		Result.bDirectional = bDirectional;
		if (Set->Rules)
			if (const auto* Custom = Set->Rules->Styles.Find(Motion)) Result.Style = *Custom;
		if (Best && Best->bOverrideStyle) Result.Style = Best->Style;
		if (Result.Style.BranchBone.IsNone()) Result.Style.BranchBone = Set->UpperBodyBone;
		break;
	}

	// 既有动画蓝图保留每个技能的静态资源及双手武器选项。只在游戏线程读取反射属性。
	if (!Result.Asset && Motion != M::None)
	{
		const auto* Character = Cast<ACharacter>(Actor);
		const auto* Mesh = Character ? Character->GetMesh() : nullptr;
		const auto* Instance = Mesh ? Cast<ULxAnimInstanceBase>(Mesh->GetAnimInstance()) : nullptr;
		const auto* GraphClass = Instance ? Instance->GetClass() : (Base ? Base->SharedGraph.Get() : nullptr);
		const auto* Graph = GraphClass ? IAnimClassInterface::GetFromClass(const_cast<UClass*>(GraphClass)) : nullptr;
		const UObject* Object = GraphClass ? GraphClass->GetDefaultObject() : nullptr;
		const bool bAction = LxMotionRules::Channel(Motion) != ELxMotionChannel::Base;
		const FLxAnimNode_ActionPlayer* Selected = nullptr;
		if (Graph && Object)
			for (const auto* Prop : Graph->GetAnimNodeProperties())
			{
				if (!Prop || !Prop->Struct->IsChildOf(FLxAnimNode_ActionPlayer::StaticStruct())) continue;
				const auto* Node = Prop->ContainerPtrToValuePtr<FLxAnimNode_ActionPlayer>(Object);
				if (Node->bAttackChannel != bAction || Node->MotionType != Motion || !Supports(Node->Animation)
					|| (bAction && Node->SkillId.IsValid() && Node->SkillId != Skill)) continue;
				if (!Selected || (Node->SkillId.IsValid() && !Selected->SkillId.IsValid())) Selected = Node;
			}
		if (Selected)
		{
			Result.Asset = Selected->Animation;
			Result.bFromGraph = true;
			if (bAction && Supports(Selected->TwoHandedAnimation) && T && T->GetMainWeapon() && T->GetMainWeapon()->IsTwoHandedWeapon())
				Result.Asset = Selected->TwoHandedAnimation;
			if (Result.Style.Layer == ELxMotionLayer::Automatic && !Selected->bUseBoneBlend) Result.Style.Layer = ELxMotionLayer::FullBody;
			Result.Style.bReceiveNotifies &= Selected->bReceiveAnimationNotifies;
		}
		else if (Instance)
		{
			auto* Authored = Instance->GetConfiguredAnimationAsset(Motion);
			if (Supports(Authored)) { Result.Asset = Authored; Result.bFromGraph = true; }
		}
	}
	auto& Style = Result.Style;
	Style.Excludes.AppendTags(DefaultsForMotion.Excludes);
	// 公用安全约束始终生效。单独改动某个速率或过渡参数不会关闭这些规则。
	if (DefaultsForMotion.bDisablePoseCorrections) Style.bDisablePoseCorrections = true;
	if (Style.Layer == ELxMotionLayer::Automatic) Style.Layer = DefaultsForMotion.Layer;
	Result.bBlocked = !Tags.HasAll(Style.Requires) || Tags.HasAny(Style.Excludes);
	if (Result.bBlocked) Result.Asset = nullptr;
	if (Style.Layer == ELxMotionLayer::Automatic)
	{
		const auto* Step = Owner()->States->Current(false);
		const auto Gait = Step ? Step->Signal.MotionType : M::Idle;
		const bool bMoving = Gait == M::Move || Gait == M::MediumMove || Gait == M::Run;
		const bool bUpper = LxCharacterMotion::IsAttack(Motion) || Motion == M::Skill || Motion == M::Defend ||
			(Motion == M::Hurt && bMoving) || (Motion == M::UseConsumable && (bMoving || Gait == M::Airborne || Gait == M::JumpStart || Gait == M::Flying));
		Style.Layer = bUpper ? ELxMotionLayer::UpperBody : ELxMotionLayer::FullBody;
	}
	Result.bUseLayer = Style.Layer == ELxMotionLayer::UpperBody;
	return Result;
}

void ULxMotionConfigModule::OnRep_Config()
{
	if (Owner()->bInitialized) Owner()->RebuildPresentation();
}
