#include "LxSkillFeedbackSubsystem.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Engine/World.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"

namespace
{
	/** 从实际释放起接收结果的最长游戏时间，单位秒。 */
	constexpr float FeedbackWindowSeconds = 4.00f;

	/** 只广播到本次施法者已有的角色事件，监听者自行决定如何处理。 */
	void BroadcastToCaster(ALxBaseCharacter* Caster, const FLxSkillFeedback& Feedback, bool bTransaction)
	{
		if (IsValid(Caster))
		{
			if (auto* T = Caster->FindComponentByClass<ULxCharacterDataTransactionComponent>())
				T->HandleEquipmentSkillFeedback(Feedback);
		}
	}
}

FGuid ULxSkillFeedbackSubsystem::BeginCast(ALxBaseCharacter* Caster, FGameplayTag SkillId, bool bNotifyRelease, bool bTransaction)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(Caster) || Caster->GetWorld() != World || !Caster->HasAuthority()) return {};

	const FGuid Id = FGuid::NewGuid();
	FCastRecord& Record = Casts.Add(Id);
	Record.Caster = Caster;
	Record.bTransaction = bTransaction;
	Record.SkillId = SkillId;
	Record.Deadline = World->GetTimeSeconds() + FeedbackWindowSeconds;
	World->GetTimerManager().SetTimer(Record.ExpiryTimer,
		FTimerDelegate::CreateUObject(this, &ThisClass::ExpireCast, Id), FeedbackWindowSeconds, false);
	if (bNotifyRelease)
	{
		FLxSkillFeedback Feedback;
		Feedback.CastId = Id;
		Feedback.SkillId = SkillId;
		Feedback.Event = ELxEquipmentTrigger::Cast;
		BroadcastToCaster(Caster, Feedback, bTransaction);
	}
	return Id;
}

void ULxSkillFeedbackSubsystem::SubmitTargetFeedback(FGuid CastId, ELxEquipmentTrigger Event, AActor* Target)
{
	FCastRecord* Record = Casts.Find(CastId);
	if (!Record) return;
	if (GetWorld()->GetTimeSeconds() > Record->Deadline || !Record->Caster.IsValid())
	{
		FinishCast(CastId, false);
		return;
	}
	const auto* Character = Cast<ALxBaseCharacter>(Target);
	if (!IsValid(Character) || Character == Record->Caster.Get() || Character->GetWorld() != GetWorld()) return;
	if (Event != ELxEquipmentTrigger::Hit && Event != ELxEquipmentTrigger::Critical) return;

	FLxSkillFeedback Feedback;
	Feedback.CastId = CastId;
	Feedback.SkillId = Record->SkillId;
	Feedback.Event = Event;
	Feedback.Target = Target;
	Feedback.TargetKinds = Character->TargetKinds;
	if (Event == ELxEquipmentTrigger::Hit)
	{
		bool bAlreadyHit = false;
		Record->HitCharacters.Add(Target, &bAlreadyHit);
		Feedback.bNewTarget = !bAlreadyHit;
	}
	Feedback.DistinctTargets = Record->HitCharacters.Num();
	// 监听者可结束流程或触发下一次施法；广播后不再访问原记录。
	BroadcastToCaster(Record->Caster.Get(), Feedback, Record->bTransaction);
}

void ULxSkillFeedbackSubsystem::FinishCast(FGuid CastId, bool bAllowMiss)
{
	FCastRecord* Record = Casts.Find(CastId);
	if (!Record) return;
	ALxBaseCharacter* Caster = Record->Caster.Get();
	const bool bMiss = bAllowMiss && Record->HitCharacters.IsEmpty()
		&& GetWorld()->GetTimeSeconds() <= Record->Deadline;
	FLxSkillFeedback Feedback;
	Feedback.CastId = CastId;
	Feedback.SkillId = Record->SkillId;
	Feedback.Event = ELxEquipmentTrigger::Miss;
	GetWorld()->GetTimerManager().ClearTimer(Record->ExpiryTimer);
	const bool bTransaction = Record->bTransaction;
	Casts.Remove(CastId);
	if (bMiss) BroadcastToCaster(Caster, Feedback, bTransaction);
}

void ULxSkillFeedbackSubsystem::ExpireCast(FGuid CastId)
{
	FCastRecord* Record = Casts.Find(CastId);
	if (!Record) return;
	if (GetWorld()->GetTimeSeconds() <= Record->Deadline)
	{
		// 定时器可恰在截止帧触发；下一帧复查以兼容暂停和严格大于的超时语义。
		Record->ExpiryTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateUObject(this, &ThisClass::ExpireCast, CastId));
		return;
	}
	Casts.Remove(CastId);
}

void ULxSkillFeedbackSubsystem::Deinitialize()
{
	GetWorld()->GetTimerManager().ClearAllTimersForObject(this);
	Casts.Reset();
	Super::Deinitialize();
}
