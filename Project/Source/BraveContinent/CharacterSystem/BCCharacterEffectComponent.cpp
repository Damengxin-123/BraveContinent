#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCGameplayDefinitions.h"
#include "Character/BCCharacterDefinition.h"

namespace
{
	/** 构造带中文原因的失败结果。 */
	FBCOperationResult Failure(const FString& Message)
	{
		FBCOperationResult Result;
		Result.Message = FText::FromString(Message);
		return Result;
	}
	/** 构造提交成功结果。 */
	FBCOperationResult Success(FGuid Handle, const TCHAR* Message = TEXT("操作已提交。"))
	{
		FBCOperationResult Result;
		Result.bSuccess = true;
		Result.Handle = Handle;
		Result.Message = FText::FromString(Message);
		return Result;
	}
	/** 防止非法数值污染整个运行状态。 */
	bool ValidNumber(float Value) { return FMath::IsFinite(Value) && FMath::Abs(Value) <= 1000000.00f; }
	/** 查询可保存于背包的占用格数。 */
	int32 BagSlots(const FBCContentState& State)
	{
		return State.Items.FilterByPredicate([](const FBCItemStack& Item) { return Item.EquippedSlot == EBCEquipmentSlot::None; }).Num();
	}
	/** 获取临时内容副本中的资源引用。 */
	float& ResourceValue(FBCContentState& State, EBCResource Resource)
	{
		switch (Resource)
		{
		case EBCResource::Mana: return State.Mana;
		case EBCResource::Stamina: return State.Stamina;
		case EBCResource::Shield: return State.Shield;
		default: return State.Health;
		}
	}
}

UBCCharacterEffectComponent::UBCCharacterEffectComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UBCCharacterEffectComponent::Initialize(UBCCharacterContentComponent* InContent)
{
	if (!Content) Content = InContent;
}

FBCEffectSource UBCCharacterEffectComponent::MakeSource(EBCSourceKind Kind, FName Name, AActor* Instigator)
{
	FBCEffectSource Source;
	Source.SourceId = FGuid::NewGuid();
	Source.Kind = Kind;
	Source.Name = Name;
	Source.Instigator = Instigator;
	return Source;
}

bool UBCCharacterEffectComponent::ValidateLeafEntries(const TArray<FBCGameplayEntry>& Entries, FString& Error)
{
	if (Entries.Num() > 128) { Error = TEXT("单组词条超过一百二十八条。"); return false; }
	for (const FBCGameplayEntry& Entry : Entries)
	{
		if (!ValidNumber(Entry.Magnitude)) { Error = TEXT("词条数值无效。"); return false; }
		if (Entry.Type == EBCEntryType::Attribute)
		{
			if (!StaticEnum<EBCAttribute>()->IsValidEnumValue(static_cast<int64>(Entry.Attribute))
				|| !StaticEnum<EBCModifier>()->IsValidEnumValue(static_cast<int64>(Entry.Modifier)))
			{ Error = TEXT("属性或运算类型无效。"); return false; }
		}
		else if (Entry.Type == EBCEntryType::Skill)
		{
			if (!IsValid(Entry.Skill) || Entry.Skill->Id.IsNone() || Entry.Count <= 0)
			{ Error = TEXT("技能授予缺少有效定义。"); return false; }
		}
		else if (Entry.Type == EBCEntryType::State)
		{
			if (Entry.StateId.IsNone() || Entry.Count <= 0) { Error = TEXT("状态授予无效。"); return false; }
		}
		else { Error = TEXT("装备、Buff 和职业内部仅允许属性、技能和状态词条，禁止循环授予。"); return false; }
	}
	return true;
}

FBCOperationResult UBCCharacterEffectComponent::Prepare(const FBCEffectPackage& Package, const FBCEffectSource& Source,
	FBCContentState& Candidate, TArray<FBCActiveEffect>& CandidateEffects) const
{
	if (!Content || !Content->Definition || !Source.SourceId.IsValid()) return Failure(TEXT("内容未初始化或缺少来源实例标识。"));
	if (Package.Entries.Num() > 128 || !ValidNumber(Package.DurationSeconds) || Package.DurationSeconds < 0.00f) return Failure(TEXT("效果包大小或持续时间无效。"));
	if (Source.bRemoveWithActor && !IsValid(Source.Instigator)) return Failure(TEXT("效果发起单位已失效。"));
	if (Source.ParentHandle.IsValid() && !CandidateEffects.ContainsByPredicate([&Source](const FBCActiveEffect& Effect) { return Effect.Handle == Source.ParentHandle; }))
		return Failure(TEXT("父效果已失效，不能提交其子效果。"));
	FGuid Handle = FGuid::NewGuid();
	FString Error;
	if (Package.Policy == EBCApplyPolicy::Persistent)
	{
		// 同来源的普通持续包只保留一份；Buff 则按来源与定义分别拥有实例。
		const int32 Existing = CandidateEffects.IndexOfByPredicate([&](const FBCActiveEffect& Effect)
		{
			return Effect.Source.SourceId == Source.SourceId && !Candidate.Buffs.ContainsByPredicate([&](const FBCBuffRecord& Buff) { return Buff.EffectHandle == Effect.Handle; });
		});
		if (Existing != INDEX_NONE) Handle = CandidateEffects[Existing].Handle;
		if (Source.ParentHandle == Handle) return Failure(TEXT("效果不能以自己作为父效果。"));
		FGuid Ancestor = Source.ParentHandle;
		for (int32 Depth = 0; Ancestor.IsValid() && Depth <= CandidateEffects.Num(); ++Depth)
		{
			if (Ancestor == Handle) return Failure(TEXT("效果来源形成循环。"));
			const FBCActiveEffect* Parent = CandidateEffects.FindByPredicate([Ancestor](const FBCActiveEffect& Effect) { return Effect.Handle == Ancestor; });
			Ancestor = Parent ? Parent->Source.ParentHandle : FGuid();
		}
		for (const FBCGameplayEntry& Entry : Package.Entries)
		{
			if (Entry.Type == EBCEntryType::Profession)
			{
				if (!IsValid(Entry.Profession) || Entry.Profession->Id.IsNone() || Entry.Count <= 0 || Entry.Count > Entry.Profession->MaxLevel
					|| !ValidateLeafEntries(Entry.Profession->LevelEntries, Error)) return Failure(Error.IsEmpty() ? TEXT("职业定义或等级无效。") : Error);
			}
			else if (!ValidateLeafEntries({Entry}, Error)) return Failure(Error);
		}
		if (Package.Entries.IsEmpty())
		{
			if (Existing == INDEX_NONE) return Failure(TEXT("没有可替换的持续效果。"));
			RemoveHandles({Handle}, Candidate, CandidateEffects);
		}
		else
		{
			FBCActiveEffect Record;
			Record.Handle = Handle;
			Record.Source = Source;
			Record.Package = Package;
			Record.ExpireAt = Package.DurationSeconds > 0.00f ? ClockSeconds + Package.DurationSeconds : 0.00;
			if (Existing == INDEX_NONE) CandidateEffects.Add(Record); else CandidateEffects[Existing] = Record;
		}
	}
	else if (Package.Policy == EBCApplyPolicy::Instant)
	{
		if (Package.Entries.IsEmpty()) return Failure(TEXT("即时效果包为空。"));
		for (const FBCGameplayEntry& Entry : Package.Entries)
			if (!ApplyInstantEntry(Entry, Source, Handle, Candidate, CandidateEffects, Error)) return Failure(Error);
	}
	else return Failure(TEXT("未知的效果应用策略。"));
	if (CandidateEffects.Num() > 256) return Failure(TEXT("活动效果数量超过上限。"));
	if (BagSlots(Candidate) > Candidate.BackpackCapacity) return Failure(TEXT("背包空间不足，整次操作未提交。"));
	return Success(Handle);
}

bool UBCCharacterEffectComponent::ApplyInstantEntry(const FBCGameplayEntry& Entry, const FBCEffectSource& Source, FGuid Receipt,
	FBCContentState& Candidate, TArray<FBCActiveEffect>& CandidateEffects, FString& Error) const
{
	if (!ValidNumber(Entry.Magnitude) || Entry.Count < -1000000 || Entry.Count > 1000000) { Error = TEXT("词条数值或数量无效。"); return false; }
	switch (Entry.Type)
	{
	case EBCEntryType::Resource:
	{
		if (!StaticEnum<EBCResource>()->IsValidEnumValue(static_cast<int64>(Entry.Resource))) { Error = TEXT("未知资源。"); return false; }
		float& Value = ResourceValue(Candidate, Entry.Resource);
		if ((Entry.Resource == EBCResource::Mana || Entry.Resource == EBCResource::Stamina) && Value + Entry.Magnitude < -KINDA_SMALL_NUMBER)
		{ Error = TEXT("角色资源不足，整次操作未提交。"); return false; }
		const EBCAttribute MaxAttribute = Entry.Resource == EBCResource::Health ? EBCAttribute::MaxHealth
			: Entry.Resource == EBCResource::Mana ? EBCAttribute::MaxMana : Entry.Resource == EBCResource::Stamina ? EBCAttribute::MaxStamina : EBCAttribute::MaxShield;
		Value = FMath::Clamp(Value + Entry.Magnitude, 0.00f, Content->GetAttribute(MaxAttribute));
		return true;
	}
	case EBCEntryType::Item:
	{
		if (!IsValid(Entry.Item) || Entry.Item->Id.IsNone() || Entry.Item->MaxStack <= 0 || Entry.Count == 0) { Error = TEXT("物品定义或数量无效。"); return false; }
		if (Entry.Item->bTwoHanded && Entry.Item->EquipmentSlot != EBCEquipmentSlot::MainHand) { Error = TEXT("双手装备必须使用主手槽位。"); return false; }
		if (Entry.Count < 0)
		{
			int32 Remaining = -Entry.Count;
			for (FBCItemStack& Item : Candidate.Items)
			{
				if (Item.Definition != Entry.Item || Item.EquippedSlot != EBCEquipmentSlot::None || (Entry.ItemInstance.IsValid() && Item.InstanceId != Entry.ItemInstance)) continue;
				const int32 Taken = FMath::Min(Remaining, Item.Count);
				Item.Count -= Taken;
				Remaining -= Taken;
				if (!Remaining) break;
			}
			if (Remaining) { Error = TEXT("指定物品数量不足或已穿戴。"); return false; }
			Candidate.Items.RemoveAll([](const FBCItemStack& Item) { return Item.Count <= 0; });
		}
		else
		{
			int32 Remaining = Entry.Count;
			const int32 StackLimit = Entry.Item->EquipmentSlot == EBCEquipmentSlot::None ? FMath::Min(Entry.Item->MaxStack, 1000000) : 1;
			for (FBCItemStack& Item : Candidate.Items)
			{
				if (Item.Definition != Entry.Item || Item.EquippedSlot != EBCEquipmentSlot::None || Item.AcquisitionSource != Source.SourceId) continue;
				const int32 Added = FMath::Min(Remaining, StackLimit - Item.Count);
				Item.Count += Added;
				Remaining -= Added;
			}
			// 先计算容量，避免极大数量造成无界实例分配。
			if (FMath::DivideAndRoundUp(Remaining, StackLimit) + BagSlots(Candidate) > Candidate.BackpackCapacity)
			{ Error = TEXT("背包空间不足。"); return false; }
			while (Remaining > 0)
			{
				FBCItemStack Item;
				Item.InstanceId = FGuid::NewGuid();
				Item.Definition = Entry.Item;
				Item.Count = FMath::Min(Remaining, StackLimit);
				Item.AcquisitionSource = Source.SourceId;
				Remaining -= Item.Count;
				Candidate.Items.Add(Item);
			}
		}
		return true;
	}
	case EBCEntryType::Equip:
	{
		FBCItemStack* Item = Candidate.Items.FindByPredicate([&](const FBCItemStack& Stack) { return Stack.InstanceId == Entry.ItemInstance; });
		if (!Item || !Item->Definition || Item->Definition->EquipmentSlot == EBCEquipmentSlot::None || Item->Count != 1)
		{ Error = TEXT("指定实例不是有效的单件装备。"); return false; }
		if (!ValidateLeafEntries(Item->Definition->EquippedEntries, Error)) return false;
		const EBCEquipmentSlot Slot = Item->Definition->EquipmentSlot;
		if (Entry.Slot != EBCEquipmentSlot::None && Entry.Slot != Slot) { Error = TEXT("装备类型与目标槽位不匹配。"); return false; }
		if (Slot == EBCEquipmentSlot::OffHand && Candidate.Items.ContainsByPredicate([](const FBCItemStack& Stack)
			{ return Stack.EquippedSlot == EBCEquipmentSlot::MainHand && Stack.Definition && Stack.Definition->bTwoHanded; }))
		{ Error = TEXT("双手主手装备正在占用副手。"); return false; }
		const bool bTwoHanded = Item->Definition->bTwoHanded;
		for (FBCItemStack& Stack : Candidate.Items)
			if (Stack.EquippedSlot == Slot || (bTwoHanded && Stack.EquippedSlot == EBCEquipmentSlot::OffHand)) Stack.EquippedSlot = EBCEquipmentSlot::None;
		Item->EquippedSlot = Slot;
		return true;
	}
	case EBCEntryType::Unequip:
	{
		FBCItemStack* Item = Candidate.Items.FindByPredicate([&](const FBCItemStack& Stack) { return Entry.Slot != EBCEquipmentSlot::None && Stack.EquippedSlot == Entry.Slot; });
		if (!Item) { Error = TEXT("槽位没有可卸下的装备。"); return false; }
		Item->EquippedSlot = EBCEquipmentSlot::None;
		return true;
	}
	case EBCEntryType::Skill:
		if (!IsValid(Entry.Skill) || Entry.Skill->Id.IsNone() || Entry.Count == 0) { Error = TEXT("技能定义无效。"); return false; }
		if (Entry.Count > 0) Candidate.LearnedSkills.AddUnique(Entry.Skill); else Candidate.LearnedSkills.Remove(Entry.Skill);
		return true;
	case EBCEntryType::State:
		if (Entry.StateId.IsNone() || Entry.Count == 0) { Error = TEXT("状态标识无效。"); return false; }
		if (Entry.Count > 0) Candidate.PermanentStates.AddUnique(Entry.StateId); else Candidate.PermanentStates.Remove(Entry.StateId);
		return true;
	case EBCEntryType::Profession:
	case EBCEntryType::Experience:
	{
		if (!IsValid(Entry.Profession) || Entry.Profession->Id.IsNone() || Entry.Profession->MaxLevel < 1 || Entry.Profession->MaxLevel > 10000
			|| !ValidNumber(Entry.Profession->ExperiencePerLevel) || Entry.Profession->ExperiencePerLevel < 1.00f
			|| !ValidateLeafEntries(Entry.Profession->LevelEntries, Error))
		{ if (Error.IsEmpty()) Error = TEXT("职业配置无效。"); return false; }
		FBCProfessionRecord* Record = Candidate.Professions.FindByPredicate([&](const FBCProfessionRecord& Value) { return Value.Definition == Entry.Profession; });
		if (Entry.Type == EBCEntryType::Experience)
		{
			if (!Record || !Record->bLearned || Entry.Magnitude < 0.00f) { Error = TEXT("尚未学习职业或经验无效。"); return false; }
			Record->Experience = FMath::Min(Record->Experience + Entry.Magnitude, (Entry.Profession->MaxLevel - 1) * Entry.Profession->ExperiencePerLevel);
		}
		else
		{
			if (Entry.Count == 0 || Entry.Count > Entry.Profession->MaxLevel) { Error = TEXT("职业等级无效。"); return false; }
			if (!Record)
			{
				FBCProfessionRecord Added;
				Added.Definition = Entry.Profession;
				Added.Source = Source;
				Candidate.Professions.Add(Added);
				Record = &Candidate.Professions.Last();
			}
			Record->bLearned = Entry.Count > 0;
			if (Entry.Count > 0) Record->Experience = FMath::Max(Record->Experience, (Entry.Count - 1) * Entry.Profession->ExperiencePerLevel);
		}
		return true;
	}
	case EBCEntryType::Buff:
	{
		if (!IsValid(Entry.Buff) || Entry.Buff->Id.IsNone() || !ValidNumber(Entry.Buff->DurationSeconds) || Entry.Buff->DurationSeconds < 0.00f
			|| !ValidNumber(Entry.Buff->PeriodSeconds) || Entry.Buff->PeriodSeconds < 0.00f || !ValidateLeafEntries(Entry.Buff->Entries, Error))
		{ if (Error.IsEmpty()) Error = TEXT("增益定义无效。"); return false; }
		for (const FBCGameplayEntry& Periodic : Entry.Buff->PeriodicEntries)
			if (Periodic.Type != EBCEntryType::Resource || !ValidNumber(Periodic.Magnitude) || Entry.Buff->PeriodSeconds < 0.01f
				|| !StaticEnum<EBCResource>()->IsValidEnumValue(static_cast<int64>(Periodic.Resource)))
			{ Error = TEXT("周期增益仅允许资源词条，周期至少为 0.01 秒。"); return false; }
		FGuid BuffHandle;
		for (const FBCBuffRecord& Buff : Candidate.Buffs)
		{
			if (Buff.Definition != Entry.Buff) continue;
			const FBCActiveEffect* Existing = CandidateEffects.FindByPredicate([&](const FBCActiveEffect& Effect) { return Effect.Handle == Buff.EffectHandle && Effect.Source.SourceId == Source.SourceId; });
			if (Existing) { BuffHandle = Existing->Handle; break; }
		}
		if (!BuffHandle.IsValid()) BuffHandle = FGuid::NewGuid();
		FGuid Ancestor = Source.ParentHandle;
		for (int32 Depth = 0; Ancestor.IsValid() && Depth <= CandidateEffects.Num(); ++Depth)
		{
			if (Ancestor == BuffHandle) { Error = TEXT("增益来源形成循环。"); return false; }
			const FBCActiveEffect* Parent = CandidateEffects.FindByPredicate([Ancestor](const FBCActiveEffect& Effect) { return Effect.Handle == Ancestor; });
			Ancestor = Parent ? Parent->Source.ParentHandle : FGuid();
		}
		FBCActiveEffect BuffEffect;
		BuffEffect.Handle = BuffHandle;
		BuffEffect.Source = Source;
		BuffEffect.Package.Entries = Entry.Buff->Entries;
		BuffEffect.Package.DurationSeconds = Entry.Buff->DurationSeconds;
		BuffEffect.ExpireAt = Entry.Buff->DurationSeconds > 0.00f ? ClockSeconds + Entry.Buff->DurationSeconds : 0.00;
		CandidateEffects.RemoveAll([BuffHandle](const FBCActiveEffect& Effect) { return Effect.Handle == BuffHandle; });
		CandidateEffects.Add(BuffEffect);
		Candidate.Buffs.RemoveAll([BuffHandle](const FBCBuffRecord& Buff) { return Buff.EffectHandle == BuffHandle; });
		FBCBuffRecord Buff;
		Buff.Definition = Entry.Buff;
		Buff.EffectHandle = BuffHandle;
		Buff.NextTickTime = Entry.Buff->PeriodSeconds > 0.00f ? ClockSeconds + Entry.Buff->PeriodSeconds : 0.00;
		Candidate.Buffs.Add(Buff);
		return true;
	}
	case EBCEntryType::RemoveBuff:
	{
		if (!IsValid(Entry.Buff)) { Error = TEXT("没有指定待移除增益。"); return false; }
		TSet<FGuid> Handles;
		for (const FBCBuffRecord& Buff : Candidate.Buffs) if (Buff.Definition == Entry.Buff) Handles.Add(Buff.EffectHandle);
		RemoveHandles(Handles, Candidate, CandidateEffects);
		return true;
	}
	default: Error = TEXT("属性修正必须使用持续包；即时资源变化请使用资源词条。"); return false;
	}
}

FBCOperationResult UBCCharacterEffectComponent::PreviewPackage(const FBCEffectPackage& Package, const FBCEffectSource& Source) const
{
	if (!Content) return Failure(TEXT("内容未初始化。"));
	FBCContentState Candidate = Content->State;
	TArray<FBCActiveEffect> Effects = ActiveEffects;
	return Prepare(Package, Source, Candidate, Effects);
}

FBCOperationResult UBCCharacterEffectComponent::ApplyPackage(const FBCEffectPackage& Package, const FBCEffectSource& Source)
{
	if (bMutating || !Content || !GetOwner()->HasAuthority()) return Failure(TEXT("当前不能提交角色效果。"));
	TGuardValue<bool> Guard(bMutating, true);
	FBCContentState Candidate = Content->State;
	TArray<FBCActiveEffect> Effects = ActiveEffects;
	FBCOperationResult Result = Prepare(Package, Source, Candidate, Effects);
	if (!Result.bSuccess) return Result;
	Record(Result.Handle, Source, Package.Policy == EBCApplyPolicy::Instant ? TEXT("即时提交") : TEXT("更新持续来源"), Result.Message, &Package);
	Commit(MoveTemp(Candidate), MoveTemp(Effects));
	return Result;
}

FBCOperationResult UBCCharacterEffectComponent::ApplyEntry(const FBCGameplayEntry& Entry, const FBCEffectSource& Source, EBCApplyPolicy Policy)
{
	FBCEffectPackage Package;
	Package.Policy = Policy;
	Package.Entries.Add(Entry);
	return ApplyPackage(Package, Source);
}

void UBCCharacterEffectComponent::RemoveHandles(TSet<FGuid> Handles, FBCContentState& Candidate, TArray<FBCActiveEffect>& Effects) const
{
	bool bAdded = true;
	while (bAdded)
	{
		bAdded = false;
		for (const FBCActiveEffect& Effect : Effects)
			if (Handles.Contains(Effect.Source.ParentHandle) && !Handles.Contains(Effect.Handle)) { Handles.Add(Effect.Handle); bAdded = true; }
	}
	Effects.RemoveAll([&](const FBCActiveEffect& Effect) { return Handles.Contains(Effect.Handle); });
	Candidate.Buffs.RemoveAll([&](const FBCBuffRecord& Buff) { return Handles.Contains(Buff.EffectHandle); });
}

FBCOperationResult UBCCharacterEffectComponent::RevokeEffect(FGuid Handle)
{
	if (!Content || bMutating || !GetOwner()->HasAuthority()) return Failure(TEXT("当前不能撤销角色效果。"));
	const FBCActiveEffect* Found = ActiveEffects.FindByPredicate([Handle](const FBCActiveEffect& Effect) { return Effect.Handle == Handle; });
	if (!Found) return Failure(TEXT("持续效果已不存在；即时操作不通过撤销回放历史。"));
	TGuardValue<bool> Guard(bMutating, true);
	Record(Handle, Found->Source, TEXT("撤销持续效果"), FText::FromString(TEXT("来源及其子效果已撤销。")), &Found->Package);
	FBCContentState Candidate = Content->State;
	TArray<FBCActiveEffect> Effects = ActiveEffects;
	RemoveHandles({Handle}, Candidate, Effects);
	Commit(MoveTemp(Candidate), MoveTemp(Effects));
	return Success(Handle);
}

FBCOperationResult UBCCharacterEffectComponent::RevokeSource(FGuid SourceId)
{
	if (!Content || bMutating || !SourceId.IsValid() || !GetOwner()->HasAuthority()) return Failure(TEXT("来源不可撤销。"));
	TSet<FGuid> Handles;
	for (const FBCActiveEffect& Effect : ActiveEffects) if (Effect.Source.SourceId == SourceId) Handles.Add(Effect.Handle);
	if (Handles.IsEmpty()) return Failure(TEXT("该来源没有活动效果。"));
	TGuardValue<bool> Guard(bMutating, true);
	for (const FBCActiveEffect& Effect : ActiveEffects) if (Handles.Contains(Effect.Handle)) Record(Effect.Handle, Effect.Source, TEXT("撤销来源"), FText::FromString(TEXT("仅移除指定来源贡献。")), &Effect.Package);
	FBCContentState Candidate = Content->State;
	TArray<FBCActiveEffect> Effects = ActiveEffects;
	RemoveHandles(Handles, Candidate, Effects);
	Commit(MoveTemp(Candidate), MoveTemp(Effects));
	return Success(SourceId);
}

void UBCCharacterEffectComponent::Commit(FBCContentState&& Candidate, TArray<FBCActiveEffect>&& Effects)
{
	Content->State = MoveTemp(Candidate);
	ActiveEffects = MoveTemp(Effects);
	Content->RebuildDerived(ActiveEffects);
	Content->NotifyChanged();
}

void UBCCharacterEffectComponent::Record(FGuid Handle, const FBCEffectSource& Source, FName Action, const FText& Description, const FBCEffectPackage* Package)
{
	FBCEffectAudit Audit;
	Audit.Handle = Handle;
	Audit.Source = Source;
	Audit.Action = Action;
	Audit.TimeSeconds = ClockSeconds;
	Audit.Description = Description;
	if (Package) Audit.Package = *Package;
	History.Add(Audit);
	if (History.Num() > 128) History.RemoveAt(0, History.Num() - 128);
}

float UBCCharacterEffectComponent::GetRemainingSeconds(FGuid Handle) const
{
	const FBCActiveEffect* Effect = ActiveEffects.FindByPredicate([Handle](const FBCActiveEffect& Value) { return Value.Handle == Handle; });
	return Effect ? (Effect->ExpireAt > 0.00 ? static_cast<float>(FMath::Max(0.00, Effect->ExpireAt - ClockSeconds)) : -1.00f) : 0.00f;
}

void UBCCharacterEffectComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Content || bMutating || !GetOwner()->HasAuthority() || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.00f) return;
	ClockSeconds += DeltaTime;
	const TArray<FBCBuffRecord> Buffs = Content->State.Buffs;
	for (const FBCBuffRecord& Buff : Buffs)
	{
		if (!Buff.Definition || Buff.Definition->PeriodSeconds <= 0.00f || Buff.Definition->PeriodicEntries.IsEmpty()) continue;
		// 每次提交可能重建数组，因此只保存句柄，不跨事务保留数组元素指针。
		for (int32 Count = 0; Count < 64; ++Count)
		{
			FBCBuffRecord* Current = Content->State.Buffs.FindByPredicate([&](const FBCBuffRecord& Value) { return Value.EffectHandle == Buff.EffectHandle; });
			const FBCActiveEffect* Effect = ActiveEffects.FindByPredicate([&](const FBCActiveEffect& Value) { return Value.Handle == Buff.EffectHandle; });
			if (!Current || !Effect || Current->NextTickTime > ClockSeconds + 0.0001 || (Effect->ExpireAt > 0.00 && Current->NextTickTime > Effect->ExpireAt + 0.0001)) break;
			Current->NextTickTime += Buff.Definition->PeriodSeconds;
			if (!Content->IsAlive()) continue;
			FBCEffectPackage Periodic;
			Periodic.Policy = EBCApplyPolicy::Instant;
			Periodic.Entries = Buff.Definition->PeriodicEntries;
			FBCEffectSource Source = Effect->Source;
			Source.ParentHandle = Effect->Handle;
			ApplyPackage(Periodic, Source);
		}
	}
	TArray<FGuid> Expired;
	for (const FBCActiveEffect& Effect : ActiveEffects)
	{
		const bool bSourceGone = Effect.Source.bRemoveWithActor && !IsValid(Effect.Source.Instigator);
		bool bExpired = Effect.ExpireAt > 0.00 && Effect.ExpireAt <= ClockSeconds;
		const FBCBuffRecord* Buff = Content->State.Buffs.FindByPredicate([&](const FBCBuffRecord& Value) { return Value.EffectHandle == Effect.Handle; });
		if (bExpired && Buff && Buff->Definition && !Buff->Definition->PeriodicEntries.IsEmpty() && Buff->NextTickTime <= Effect.ExpireAt + 0.0001) bExpired = false;
		if (bSourceGone || bExpired) Expired.Add(Effect.Handle);
	}
	for (FGuid Handle : Expired) RevokeEffect(Handle);
}

void UBCCharacterEffectComponent::AdvanceResources(float DeltaSeconds, bool bSprinting)
{
	if (!Content || bMutating || !Content->IsAlive() || !GetOwner()->HasAuthority() || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.00f) return;
	TGuardValue<bool> Guard(bMutating, true);
	const float OldHealth = Content->State.Health, OldMana = Content->State.Mana, OldStamina = Content->State.Stamina;
	Content->State.Health = FMath::Clamp(OldHealth + Content->GetAttribute(EBCAttribute::HealthRecovery) * DeltaSeconds, 0.00f, Content->GetAttribute(EBCAttribute::MaxHealth));
	Content->State.Mana = FMath::Clamp(OldMana + Content->GetAttribute(EBCAttribute::ManaRecovery) * DeltaSeconds, 0.00f, Content->GetAttribute(EBCAttribute::MaxMana));
	const float Rate = bSprinting ? -FMath::Max(0.00f, Content->Definition->SprintCost) : Content->GetAttribute(EBCAttribute::StaminaRecovery);
	Content->State.Stamina = FMath::Clamp(OldStamina + Rate * DeltaSeconds, 0.00f, Content->GetAttribute(EBCAttribute::MaxStamina));
	if (OldHealth != Content->State.Health || OldMana != Content->State.Mana || OldStamina != Content->State.Stamina) Content->NotifyChanged();
}

void UBCCharacterEffectComponent::ResetResources()
{
	if (!Content || bMutating || !GetOwner()->HasAuthority()) return;
	TGuardValue<bool> Guard(bMutating, true);
	Content->State.Health = Content->GetAttribute(EBCAttribute::MaxHealth);
	Content->State.Mana = Content->GetAttribute(EBCAttribute::MaxMana);
	Content->State.Stamina = Content->GetAttribute(EBCAttribute::MaxStamina);
	Content->State.Shield = 0.00f;
	Content->NotifyChanged();
}

void UBCCharacterEffectComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActiveEffects.Reset();
	History.Reset();
	Content = nullptr;
	Super::EndPlay(EndPlayReason);
}
