#include "UI/BCCharacterPanelWidget.h"
#include "UI/BCCharacterDataRowWidget.h"
#include "Character/BCCharacter.h"
#include "Character/BCCharacterDefinition.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "CharacterSystem/BCCharacterAttackComponent.h"
#include "CharacterSystem/BCGameplayDefinitions.h"
#include "Player/BCPlayerController.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"

namespace
{
	/** 取得配置中的可读名称，缺失名称时保留可识别的定义标识。 */
	FString DefinitionName(const UBCGameplayDefinition* Definition)
	{
		return Definition ? (Definition->DisplayName.IsEmpty() ? Definition->Id.ToString() : Definition->DisplayName.ToString()) : TEXT("未知定义");
	}
	/** 把结构化词条转换为说明，文字不参与反向解析。 */
	FString EntryText(const FBCGameplayEntry& Entry, float Scale = 1.00f)
	{
		const float Value = Entry.Magnitude * Scale;
		switch (Entry.Type)
		{
		case EBCEntryType::Attribute:
		{
			const FString Name = StaticEnum<EBCAttribute>()->GetDisplayNameTextByValue(static_cast<int64>(Entry.Attribute)).ToString();
			if (Entry.Modifier == EBCModifier::Add) return FString::Printf(TEXT("%s %+.2f"), *Name, Value);
			return FString::Printf(TEXT("%s %s %+.2f%%"), *Name, Entry.Modifier == EBCModifier::BasePercent ? TEXT("基础") : TEXT("总量"), Value * 100.00f);
		}
		case EBCEntryType::Resource:
			return FString::Printf(TEXT("%s %+.2f"), *StaticEnum<EBCResource>()->GetDisplayNameTextByValue(static_cast<int64>(Entry.Resource)).ToString(), Entry.Magnitude);
		case EBCEntryType::Skill: return TEXT("授予技能：") + DefinitionName(Entry.Skill);
		case EBCEntryType::Buff: return TEXT("添加增益：") + DefinitionName(Entry.Buff);
		case EBCEntryType::Profession: return TEXT("授予职业：") + DefinitionName(Entry.Profession);
		case EBCEntryType::State: return TEXT("状态：") + Entry.StateId.ToString();
		default: return StaticEnum<EBCEntryType>()->GetDisplayNameTextByValue(static_cast<int64>(Entry.Type)).ToString();
		}
	}
	/** 汇总定义中的词条，保留真实数值和运算语义。 */
	FString EntriesText(const TArray<FBCGameplayEntry>& Entries, float Scale = 1.00f)
	{
		TArray<FString> Lines;
		for (const FBCGameplayEntry& Entry : Entries) Lines.Add(EntryText(Entry, Scale));
		return FString::Join(Lines, TEXT("；"));
	}
	/** 将来源转换成玩家可读信息，避免把内部 GUID 当成名称。 */
	FString SourceText(const FBCEffectSource& Source, const UBCCharacterContentComponent* Content)
	{
		FString Text = StaticEnum<EBCSourceKind>()->GetDisplayNameTextByValue(static_cast<int64>(Source.Kind)).ToString();
		if (!Content) return Text;
		for (const FBCItemStack& Item : Content->GetItems())
			if (Item.Definition && Item.InstanceId == Source.SourceId) return Text + TEXT(" · ") + DefinitionName(Item.Definition);
		for (const UBCSkillDefinition* Skill : Content->GetSkills())
			if (Skill && Skill->Id == Source.Name) return Text + TEXT(" · ") + DefinitionName(Skill);
		for (const FBCProfessionRecord& Record : Content->GetProfessions())
			if (Record.Definition && Record.Source.SourceId == Source.SourceId) return TEXT("职业 · ") + DefinitionName(Record.Definition);
		return Text;
	}
	/** 使用稳定实例身份生成列表键。 */
	FName InstanceKey(const TCHAR* Prefix, FGuid Id)
	{
		return FName(*(FString(Prefix) + Id.ToString(EGuidFormats::Digits)));
	}
}

UBCCharacterPanelWidget::UBCCharacterPanelWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetIsFocusable(true);
	RowWidgetClass = TSoftClassPtr<UBCCharacterDataRowWidget>(FSoftObjectPath(TEXT("/Game/开发测试/早期原型/角色系统/界面/数据行.数据行_C")));
}

void UBCCharacterPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (BackpackTab) BackpackTab->OnClicked.AddUniqueDynamic(this, &UBCCharacterPanelWidget::OpenBackpack);
	if (EquipmentTab) EquipmentTab->OnClicked.AddUniqueDynamic(this, &UBCCharacterPanelWidget::OpenEquipment);
	if (AttributesTab) AttributesTab->OnClicked.AddUniqueDynamic(this, &UBCCharacterPanelWidget::OpenAttributes);
	if (BuffsTab) BuffsTab->OnClicked.AddUniqueDynamic(this, &UBCCharacterPanelWidget::OpenBuffs);
	if (SkillsTab) SkillsTab->OnClicked.AddUniqueDynamic(this, &UBCCharacterPanelWidget::OpenSkills);
	if (ProfessionsTab) ProfessionsTab->OnClicked.AddUniqueDynamic(this, &UBCCharacterPanelWidget::OpenProfessions);
	if (CloseButton) CloseButton->OnClicked.AddUniqueDynamic(this, &UBCCharacterPanelWidget::ClosePanel);
	RefreshView();
}

void UBCCharacterPanelWidget::UnbindContent()
{
	if (BoundContent.IsValid()) BoundContent->OnChanged.Remove(ContentChangedHandle);
	BoundContent.Reset();
	ContentChangedHandle.Reset();
}

void UBCCharacterPanelWidget::BindCharacter(ABCCharacter* InCharacter)
{
	if (ObservedCharacter.Get() == InCharacter && BoundContent.IsValid()) return;
	UnbindContent();
	ClearRows();
	++BindingVersion;
	ObservedCharacter = InCharacter;
	ScrollOffsets.Reset();
	LastResult = FBCOperationResult();
	if (ResultText) ResultText->SetText(FText::GetEmpty());
	if (InCharacter)
	{
		BoundContent = InCharacter->GetContent();
		ContentChangedHandle = BoundContent->OnChanged.AddUObject(this, &UBCCharacterPanelWidget::HandleContentChanged);
	}
	bDataDirty = true;
	if (bPanelOpen) RefreshView();
}

void UBCCharacterPanelWidget::SetPanelOpen(bool bOpen)
{
	if (bPanelOpen && !bOpen && RowsBox) ScrollOffsets.Add(CurrentPage, RowsBox->GetScrollOffset());
	bPanelOpen = bOpen;
	SetVisibility(bOpen ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (bOpen)
	{
		RefreshView();
		if (RowsBox) RowsBox->SetScrollOffset(ScrollOffsets.FindRef(CurrentPage));
	}
}

void UBCCharacterPanelWidget::SelectPage(EBCCharacterPage Page)
{
	if (Page < EBCCharacterPage::Backpack || Page > EBCCharacterPage::Professions) return;
	if (Page != CurrentPage)
	{
		if (RowsBox) ScrollOffsets.Add(CurrentPage, RowsBox->GetScrollOffset());
		CurrentPage = Page;
		ClearRows();
		if (ResultText) ResultText->SetText(FText::GetEmpty());
	}
	RefreshView();
	if (RowsBox) RowsBox->SetScrollOffset(ScrollOffsets.FindRef(CurrentPage));
}

TArray<FBCCharacterPanelRow> UBCCharacterPanelWidget::BuildRows() const
{
	TArray<FBCCharacterPanelRow> Rows;
	ABCCharacter* Character = ObservedCharacter.Get();
	if (!IsValid(Character) || !BoundContent.IsValid()) return Rows;
	const UBCCharacterContentComponent* Content = BoundContent.Get();
	const UBCCharacterEffectComponent* Effects = Character->GetEffects();
	const UBCCharacterAttackComponent* Attack = Character->GetAttack();
	const bool bAlive = Content->IsAlive();
	const TArray<FBCItemStack> Items = Content->GetItems();
	switch (CurrentPage)
	{
	case EBCCharacterPage::Backpack:
		for (const FBCItemStack& Item : Items)
		{
			if (!Item.Definition || Item.EquippedSlot != EBCEquipmentSlot::None) continue;
			FBCCharacterPanelRow Row;
			Row.Key = InstanceKey(TEXT("Item."), Item.InstanceId);
			Row.ItemInstance = Item.InstanceId;
			Row.Item = Item.Definition;
			Row.Title = FText::FromString(FString::Printf(TEXT("%s  × %d"), *DefinitionName(Item.Definition), Item.Count));
			FString Detail = Item.Definition->EquipmentSlot == EBCEquipmentSlot::None ? TEXT("背包物品")
				: StaticEnum<EBCEquipmentSlot>()->GetDisplayNameTextByValue(static_cast<int64>(Item.Definition->EquipmentSlot)).ToString() + (Item.Definition->bTwoHanded ? TEXT(" · 双手装备") : TEXT("装备"));
			if (!Item.Definition->UseEntries.IsEmpty())
			{
				Detail += TEXT("\n使用：") + EntriesText(Item.Definition->UseEntries);
				Row.PrimaryAction = EBCPanelAction::UseItem;
				Row.PrimaryLabel = FText::FromString(TEXT("使用"));
				Row.bPrimaryEnabled = bAlive;
			}
			if (Item.Definition->EquipmentSlot != EBCEquipmentSlot::None)
			{
				Detail += TEXT("\n穿戴：") + EntriesText(Item.Definition->EquippedEntries);
				if (Row.PrimaryAction == EBCPanelAction::None)
				{
					Row.PrimaryAction = EBCPanelAction::Equip;
					Row.PrimaryLabel = FText::FromString(TEXT("穿戴"));
					Row.bPrimaryEnabled = bAlive;
				}
				else
				{
					Row.SecondaryAction = EBCPanelAction::Equip;
					Row.SecondaryLabel = FText::FromString(TEXT("穿戴"));
					Row.bSecondaryEnabled = bAlive;
				}
			}
			Row.Details = FText::FromString(Detail);
			Rows.Add(Row);
		}
		break;
	case EBCCharacterPage::Equipment:
		for (EBCEquipmentSlot EquipmentSlot : {EBCEquipmentSlot::MainHand, EBCEquipmentSlot::OffHand, EBCEquipmentSlot::Body})
		{
			const FBCItemStack* Item = Items.FindByPredicate([EquipmentSlot](const FBCItemStack& Value) { return Value.EquippedSlot == EquipmentSlot; });
			FBCCharacterPanelRow Row;
			Row.Slot = EquipmentSlot;
			const FString SlotName = StaticEnum<EBCEquipmentSlot>()->GetDisplayNameTextByValue(static_cast<int64>(EquipmentSlot)).ToString();
			Row.Key = FName(*FString::Printf(TEXT("Equipment.%d.%s"), static_cast<int32>(EquipmentSlot), Item ? *Item->InstanceId.ToString(EGuidFormats::Digits) : TEXT("Empty")));
			Row.Title = FText::FromString(SlotName + TEXT(" · ") + (Item ? DefinitionName(Item->Definition) : TEXT("未装备")));
			if (Item && Item->Definition)
			{
				Row.Item = Item->Definition;
				Row.ItemInstance = Item->InstanceId;
				Row.Details = FText::FromString(EntriesText(Item->Definition->EquippedEntries));
				Row.PrimaryAction = EBCPanelAction::Unequip;
				Row.PrimaryLabel = FText::FromString(TEXT("卸下"));
				Row.bPrimaryEnabled = bAlive;
			}
			else
			{
				const bool bOccupied = EquipmentSlot == EBCEquipmentSlot::OffHand && Items.ContainsByPredicate([](const FBCItemStack& Value)
					{ return Value.EquippedSlot == EBCEquipmentSlot::MainHand && Value.Definition && Value.Definition->bTwoHanded; });
				Row.Details = FText::FromString(bOccupied ? TEXT("双手主手装备正在占用此槽位。") : TEXT("可在背包页穿戴对应装备。"));
			}
			Rows.Add(Row);
		}
		break;
	case EBCCharacterPage::Attributes:
		for (EBCResource Resource : {EBCResource::Health, EBCResource::Mana, EBCResource::Stamina, EBCResource::Shield})
		{
			const EBCAttribute Limit = Resource == EBCResource::Health ? EBCAttribute::MaxHealth : Resource == EBCResource::Mana ? EBCAttribute::MaxMana
				: Resource == EBCResource::Stamina ? EBCAttribute::MaxStamina : EBCAttribute::MaxShield;
			const float Current = Content->GetResource(Resource), Maximum = Content->GetAttribute(Limit);
			FBCCharacterPanelRow Row;
			Row.Key = FName(*FString::Printf(TEXT("Resource.%d"), static_cast<int32>(Resource)));
			Row.Title = StaticEnum<EBCResource>()->GetDisplayNameTextByValue(static_cast<int64>(Resource));
			Row.Details = FText::FromString(FString::Printf(TEXT("当前 %.2f / 上限 %.2f"), Current, Maximum));
			Row.Progress = Maximum > 0.00f ? Current / Maximum : 0.00f;
			Rows.Add(Row);
		}
		for (int32 Index = 0; Index <= static_cast<int32>(EBCAttribute::StaminaRecovery); ++Index)
		{
			const EBCAttribute Attribute = static_cast<EBCAttribute>(Index);
			FBCCharacterPanelRow Row;
			Row.Key = FName(*FString::Printf(TEXT("Attribute.%d"), Index));
			Row.Title = StaticEnum<EBCAttribute>()->GetDisplayNameTextByValue(Index);
			const float Value = Content->GetAttribute(Attribute);
			FString Detail = Attribute == EBCAttribute::CriticalChance ? FString::Printf(TEXT("当前 %.2f%%"), Value * 100.00f)
				: FString::Printf(TEXT("当前 %.2f%s"), Value, Attribute == EBCAttribute::MoveSpeedMultiplier || Attribute == EBCAttribute::CriticalMultiplier ? TEXT(" 倍") : TEXT(""));
			const TArray<FBCAttributeContribution> Sources = Content->GetAttributeContributions(Attribute);
			Detail += TEXT("\n来源：角色基础配置");
			for (const FBCAttributeContribution& Source : Sources) Detail += TEXT("\n") + SourceText(Source.Source, Content) + TEXT("：") + EntryText(Source.Entry);
			Row.Details = FText::FromString(Detail);
			Rows.Add(Row);
		}
		break;
	case EBCCharacterPage::Buffs:
	{
		const TArray<FBCActiveEffect> Ledger = Effects->GetActiveEffects();
		for (const FBCBuffRecord& Buff : Content->GetBuffs())
		{
			if (!Buff.Definition) continue;
			FBCCharacterPanelRow Row;
			Row.Key = InstanceKey(TEXT("Buff."), Buff.EffectHandle);
			Row.Title = FText::FromString(DefinitionName(Buff.Definition));
			const float Remaining = Effects->GetRemainingSeconds(Buff.EffectHandle);
			FString Detail = Remaining < 0.00f ? TEXT("常驻增益") : FString::Printf(TEXT("剩余 %.2f 秒"), Remaining);
			if (const FBCActiveEffect* Effect = Ledger.FindByPredicate([&](const FBCActiveEffect& Value) { return Value.Handle == Buff.EffectHandle; }))
				Detail += TEXT(" · 来源：") + SourceText(Effect->Source, Content);
			Detail += TEXT("\n") + EntriesText(Buff.Definition->Entries);
			if (!Buff.Definition->PeriodicEntries.IsEmpty()) Detail += FString::Printf(TEXT("\n每 %.2f 秒：%s"), Buff.Definition->PeriodSeconds, *EntriesText(Buff.Definition->PeriodicEntries));
			Row.Details = FText::FromString(Detail);
			Row.Progress = Remaining >= 0.00f && Buff.Definition->DurationSeconds > 0.00f ? Remaining / Buff.Definition->DurationSeconds : -1.00f;
			Rows.Add(Row);
		}
		break;
	}
	case EBCCharacterPage::Skills:
		for (UBCSkillDefinition* Skill : Content->GetSkills())
		{
			if (!Skill) continue;
			FBCCharacterPanelRow Row;
			Row.Key = FName(*(TEXT("Skill.") + Skill->GetPathName()));
			Row.Skill = Skill;
			Row.Title = FText::FromString(DefinitionName(Skill));
			Row.PrimaryAction = EBCPanelAction::CastSkill;
			ABCCharacter* Target = Attack->FindTarget(Skill);
			const float Cooldown = Attack->GetCooldownRemaining(Skill);
			FString Label = TEXT("释放");
			if (!bAlive) Label = TEXT("角色已死亡");
			else if (Content->HasState(TEXT("State.Stunned")) || Content->HasState(TEXT("State.Silenced"))) Label = TEXT("状态限制");
			else if (Attack->GetCurrentCastId().IsValid()) Label = TEXT("施法中");
			else if (Cooldown > 0.00f) Label = FString::Printf(TEXT("冷却 %.2f秒"), Cooldown);
			else if (Content->GetResource(EBCResource::Mana) < Skill->ManaCost) Label = TEXT("法力不足");
			else if (Content->GetResource(EBCResource::Stamina) < Skill->StaminaCost) Label = TEXT("体力不足");
			else if (!Target) Label = TEXT("无有效目标");
			else Row.bPrimaryEnabled = true;
			Row.PrimaryLabel = FText::FromString(Label);
			FString TargetName = Skill->bSelfTarget ? TEXT("自身") : TEXT("前方范围内无敌人");
			if (Target && !Skill->bSelfTarget && Target->GetContent()->GetDefinition()) TargetName = Target->GetContent()->GetDefinition()->CharacterName.ToString();
			FString Detail = FString::Printf(TEXT("法力 %.2f · 体力 %.2f · 距离 %.2f 米\n准备 %.2f 秒 · 冷却 %.2f 秒 · 目标：%s"),
				Skill->ManaCost, Skill->StaminaCost, Skill->RangeMeters, Skill->CastSeconds, Skill->CooldownSeconds, *TargetName);
			if (!Skill->bSelfTarget) Detail += FString::Printf(TEXT("\n伤害：基础 %.2f + 攻击 × %.2f"), Skill->BaseDamage, Skill->AttackMultiplier);
			if (!Skill->HitEntries.IsEmpty()) Detail += TEXT("\n") + EntriesText(Skill->HitEntries);
			Row.Details = FText::FromString(Detail);
			Row.Progress = Cooldown > 0.00f && Skill->CooldownSeconds > 0.00f ? 1.00f - Cooldown / Skill->CooldownSeconds : -1.00f;
			Rows.Add(Row);
		}
		break;
	case EBCCharacterPage::Professions:
	{
		const TArray<FBCProfessionRecord> Records = Content->GetProfessions();
		TArray<UBCProfessionDefinition*> Definitions;
		for (const FBCProfessionRecord& Record : Records) if (Record.Definition && Content->GetProfessionLevel(Record.Definition) > 0) Definitions.AddUnique(Record.Definition);
		for (const FBCActiveEffect& Effect : Effects->GetActiveEffects())
			for (const FBCGameplayEntry& Entry : Effect.Package.Entries) if (Entry.Type == EBCEntryType::Profession && Entry.Profession) Definitions.AddUnique(Entry.Profession);
		for (UBCProfessionDefinition* Definition : Definitions)
		{
			FBCCharacterPanelRow Row;
			Row.Key = FName(*(TEXT("Profession.") + Definition->GetPathName()));
			Row.Title = FText::FromString(DefinitionName(Definition));
			const int32 Level = Content->GetProfessionLevel(Definition);
			FString Detail = FString::Printf(TEXT("有效等级 %d / %d"), Level, Definition->MaxLevel);
			const FBCProfessionRecord* Personal = Records.FindByPredicate([&](const FBCProfessionRecord& Record) { return Record.Definition == Definition && Record.bLearned; });
			if (Personal)
			{
				const float PerLevel = FMath::Max(1.00f, Definition->ExperiencePerLevel);
				const int32 PersonalLevel = FMath::Clamp(1 + FMath::FloorToInt(Personal->Experience / PerLevel), 1, Definition->MaxLevel);
				const float InLevel = FMath::Fmod(Personal->Experience, PerLevel);
				Detail += FString::Printf(TEXT(" · 个人等级 %d\n累计经验 %.2f"), PersonalLevel, Personal->Experience);
				Detail += PersonalLevel >= Definition->MaxLevel ? TEXT(" · 已满级") : FString::Printf(TEXT(" · 距下一级 %.2f"), PerLevel - InLevel);
				Row.Progress = PersonalLevel >= Definition->MaxLevel ? 1.00f : InLevel / PerLevel;
			}
			else Detail += TEXT("\n由持续来源临时授予，个人尚未学习。");
			Detail += TEXT("\n当前贡献：") + EntriesText(Definition->LevelEntries, static_cast<float>(Level));
			Row.Details = FText::FromString(Detail);
			Rows.Add(Row);
		}
		break;
	}
	}
	for (FBCCharacterPanelRow& Row : Rows) { Row.Page = CurrentPage; Row.BindingVersion = BindingVersion; }
	return Rows;
}

void UBCCharacterPanelWidget::ClearRows()
{
	for (UBCCharacterDataRowWidget* Row : RowWidgets) if (Row) Row->OnAction.RemoveAll(this);
	if (RowsBox) RowsBox->ClearChildren();
	RowWidgets.Reset();
	CurrentRows.Reset();
}

void UBCCharacterPanelWidget::ReconcileRows(const TArray<FBCCharacterPanelRow>& Rows)
{
	bool bSameKeys = Rows.Num() == CurrentRows.Num() && RowWidgets.Num() == Rows.Num();
	if (bSameKeys) for (int32 Index = 0; Index < Rows.Num(); ++Index) if (Rows[Index].Key != CurrentRows[Index].Key) { bSameKeys = false; break; }
	if (!bSameKeys)
	{
		const float PreviousScroll = RowsBox ? RowsBox->GetScrollOffset() : 0.00f;
		ClearRows();
		UClass* RowClass = RowWidgetClass.LoadSynchronous();
		if (RowsBox && RowClass)
		{
			for (const FBCCharacterPanelRow& Data : Rows)
			{
				UBCCharacterDataRowWidget* Row = CreateWidget<UBCCharacterDataRowWidget>(GetOwningPlayer(), RowClass);
				if (!Row) continue;
				Row->SetRowData(Data);
				Row->OnAction.AddUObject(this, &UBCCharacterPanelWidget::HandleRowAction);
				if (UScrollBoxSlot* RowSlot = Cast<UScrollBoxSlot>(RowsBox->AddChild(Row))) RowSlot->SetPadding(FMargin(0.00f, 0.00f, 0.00f, 8.00f));
				RowWidgets.Add(Row);
			}
			RowsBox->SetScrollOffset(PreviousScroll);
		}
	}
	else for (int32 Index = 0; Index < Rows.Num(); ++Index) if (RowWidgets[Index]) RowWidgets[Index]->SetRowData(Rows[Index]);
	CurrentRows = Rows;
}

void UBCCharacterPanelWidget::RefreshView()
{
	RequestUIRefresh();
}

FBCOperationResult UBCCharacterPanelWidget::ExecuteRowAction(FName Key, EBCPanelAction Action, int32 ExpectedBindingVersion)
{
	FBCOperationResult Result;
	Result.Message = FText::FromString(TEXT("面板或数据行已失效，请重新选择。"));
	ABCCharacter* Character = ObservedCharacter.Get();
	const FBCCharacterPanelRow* Found = CurrentRows.FindByPredicate([Key](const FBCCharacterPanelRow& Row) { return Row.Key == Key; });
	if (!bPanelOpen || !IsValid(Character) || !GetOwningPlayer() || GetOwningPlayer()->GetPawn() != Character
		|| ExpectedBindingVersion != BindingVersion || !Found || Found->Page != CurrentPage
		|| Action == EBCPanelAction::None || (Action != Found->PrimaryAction && Action != Found->SecondaryAction))
	{ PresentResult(Result); return Result; }
	const FBCCharacterPanelRow Row = *Found;
	UBCCharacterContentComponent* Content = Character->GetContent();
	if (!Content->IsAlive()) { Result.Message = FText::FromString(TEXT("角色已死亡，不能执行该操作。")); PresentResult(Result); return Result; }
	if (Action == EBCPanelAction::CastSkill)
	{
		Result = Character->GetAttack()->TryStartSkill(Row.Skill, Character->GetAttack()->FindTarget(Row.Skill));
		if (Result.bSuccess) Result.Message = FText::FromString(TEXT("开始释放：") + DefinitionName(Row.Skill));
	}
	else
	{
		const TArray<FBCItemStack> Items = Content->GetItems();
		const FBCItemStack* Item = Items.FindByPredicate([&](const FBCItemStack& Value) { return Value.InstanceId == Row.ItemInstance && Value.Definition == Row.Item; });
		if (Item)
		{
			if (Action == EBCPanelAction::UseItem && Item->EquippedSlot == EBCEquipmentSlot::None) Result = Content->UseItem(Row.ItemInstance);
			else if (Action == EBCPanelAction::Equip && Item->EquippedSlot == EBCEquipmentSlot::None) Result = Content->EquipItem(Row.ItemInstance);
			else if (Action == EBCPanelAction::Unequip && Item->EquippedSlot == Row.Slot && Content->GetEquippedInstance(Row.Slot) == Row.ItemInstance) Result = Content->Unequip(Row.Slot);
			if (Result.bSuccess) Result.Message = FText::FromString(StaticEnum<EBCPanelAction>()->GetDisplayNameTextByValue(static_cast<int64>(Action)).ToString() + TEXT("成功：") + DefinitionName(Row.Item));
		}
	}
	bDataDirty = true;
	PresentResult(Result);
	return Result;
}

void UBCCharacterPanelWidget::PresentResult(const FBCOperationResult& Result)
{
	LastResult = Result;
	if (ResultText)
	{
		ResultText->SetText(Result.Message);
		ResultText->SetColorAndOpacity(FSlateColor(Result.bSuccess ? FLinearColor(0.45f, 0.90f, 0.65f) : FLinearColor(1.00f, 0.60f, 0.48f)));
	}
	OnOperationCompleted(Result);
}

void UBCCharacterPanelWidget::HandleRowAction(const FBCCharacterPanelRow& Row, EBCPanelAction Action)
{
	ExecuteRowAction(Row.Key, Action, Row.BindingVersion);
}

void UBCCharacterPanelWidget::HandleContentChanged() { bDataDirty = true; }

void UBCCharacterPanelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bPanelOpen) return;
	RefreshElapsed += InDeltaTime;
	if (RefreshElapsed >= 0.10f)
	{
		RefreshElapsed = 0.00f;
		// 动态剩余时间需要定期查询，业务事件只标记刷新，不在按钮回调中销毁控件。
		if (bDataDirty || CurrentPage == EBCCharacterPage::Buffs || CurrentPage == EBCCharacterPage::Skills || !ObservedCharacter.IsValid()) RefreshView();
	}
}

FReply UBCCharacterPanelWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Tab || InKeyEvent.GetKey() == EKeys::Escape) { ClosePanel(); return FReply::Handled(); }
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply UBCCharacterPanelWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}

void UBCCharacterPanelWidget::ClosePanel()
{
	if (ABCPlayerController* Controller = Cast<ABCPlayerController>(GetOwningPlayer())) Controller->SetDataPanelOpen(false);
}

void UBCCharacterPanelWidget::OpenBackpack() { SelectPage(EBCCharacterPage::Backpack); }
void UBCCharacterPanelWidget::OpenEquipment() { SelectPage(EBCCharacterPage::Equipment); }
void UBCCharacterPanelWidget::OpenAttributes() { SelectPage(EBCCharacterPage::Attributes); }
void UBCCharacterPanelWidget::OpenBuffs() { SelectPage(EBCCharacterPage::Buffs); }
void UBCCharacterPanelWidget::OpenSkills() { SelectPage(EBCCharacterPage::Skills); }
void UBCCharacterPanelWidget::OpenProfessions() { SelectPage(EBCCharacterPage::Professions); }

void UBCCharacterPanelWidget::NativeDestruct()
{
	UnbindContent();
	ClearRows();
	for (UButton* Button : {BackpackTab.Get(), EquipmentTab.Get(), AttributesTab.Get(), BuffsTab.Get(), SkillsTab.Get(), ProfessionsTab.Get(), CloseButton.Get()})
		if (Button) Button->OnClicked.RemoveAll(this);
	Super::NativeDestruct();
}

void UBCCharacterPanelWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	bDataDirty = false;
	const FText PageName = StaticEnum<EBCCharacterPage>()->GetDisplayNameTextByValue(static_cast<int64>(CurrentPage));
	if (PageTitle) PageTitle->SetText(FText::FromString(TEXT("角色 · ") + PageName.ToString()));
	FString Summary = TEXT("等待角色数据");
	if (ABCCharacter* Character = ObservedCharacter.Get())
	{
		const FBCCharacterSnapshot Snapshot = Character->GetSnapshot();
		Summary = FString::Printf(TEXT("%s   生命 %.2f / %.2f   法力 %.2f / %.2f   体力 %.2f / %.2f"),
			*Snapshot.CharacterName.ToString(), Snapshot.Health, Snapshot.MaxHealth, Snapshot.Mana, Snapshot.MaxMana, Snapshot.Stamina, Snapshot.MaxStamina);
		if (CurrentPage == EBCCharacterPage::Backpack)
		{
			const TArray<FBCItemStack> Items = Character->GetContent()->GetItems();
			const int32 Used = Items.FilterByPredicate([](const FBCItemStack& Item) { return Item.EquippedSlot == EBCEquipmentSlot::None; }).Num();
			Summary += FString::Printf(TEXT("\n背包 %d / %d 格 · 已穿戴物品见装备页"), Used, Character->GetContent()->GetBackpackCapacity());
		}
		if (CurrentPage == EBCCharacterPage::Skills) Summary += TEXT("\n敌对技能使用前方最近有效目标；释放后可关闭窗口继续行动。");
		if (!Snapshot.bAlive) Summary += TEXT("\n角色已死亡，当前只能查看数据。");
	}
	if (SummaryText) SummaryText->SetText(FText::FromString(Summary));
	ReconcileRows(BuildRows());
	if (EmptyText)
	{
		EmptyText->SetVisibility(CurrentRows.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		EmptyText->SetText(FText::FromString(ObservedCharacter.IsValid() ? TEXT("当前没有可显示的内容。") : TEXT("当前未控制角色。")));
	}
	const TArray<UButton*> Tabs = {BackpackTab, EquipmentTab, AttributesTab, BuffsTab, SkillsTab, ProfessionsTab};
	for (int32 Index = 0; Index < Tabs.Num(); ++Index)
		if (Tabs[Index]) Tabs[Index]->SetBackgroundColor(Index == static_cast<int32>(CurrentPage) ? FLinearColor(0.10f, 0.45f, 0.62f) : FLinearColor(0.12f, 0.18f, 0.23f));
}
