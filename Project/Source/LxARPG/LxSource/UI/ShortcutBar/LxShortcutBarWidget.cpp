#include "LxShortcutBarWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/Button.h"
#include "LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxPlayerSettingsSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemGridWidget.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"

namespace
{
	/** 将快捷键零至九映射到角色快捷栏索引。 */
	int32 ShortcutInputActionToIndex(ELxInputActionID InInputActionID)
	{
		return static_cast<int32>(InInputActionID) - static_cast<int32>(ELxInputActionID::Shortcut0);
	}
}

void ULxShortcutBarWidget::UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction)
{
	if (CharacterTransaction)
	{
		CharacterTransaction->OnAppearanceChanged.RemoveAll(this);
		if (CharacterTransaction->ShortcutReceiver.IsBoundToObject(this))
			CharacterTransaction->ShortcutReceiver.Unbind();
	}
	CancelShortcutUse();
	ClearShortcutSelection();
	Super::UpdateUIComponents(InTransaction);
	RegisterShortcutInputActions();
	BindBasicAttackSlot();
	for (const auto& Pair : ShortcutGridMap)
	{
		if (Pair.Value)
		{
			Pair.Value->UpdateUIComponents(InTransaction);
			SetupShortcutItemGrid(Pair.Value, Pair.Key);
		}
	}
}

void ULxShortcutBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BasicGrid = Cast<ULxItemGridWidget>(GetWidgetFromName(TEXT("普攻格")));
	BasicButton = Cast<UButton>(GetWidgetFromName(TEXT("普攻选择")));
	if (BasicButton) BasicButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectBasicAttack);
	BindBasicAttackSlot();
	RegisterShortcutInputActions();
}

void ULxShortcutBarWidget::NativeDestruct()
{
	if (CharacterTransaction)
	{
		CharacterTransaction->OnAppearanceChanged.RemoveAll(this);
		if (CharacterTransaction->ShortcutReceiver.IsBoundToObject(this))
			CharacterTransaction->ShortcutReceiver.Unbind();
	}
	if (BasicButton) BasicButton->OnClicked.RemoveDynamic(this, &ThisClass::SelectBasicAttack);
	BasicWeapon.Reset();
	CancelShortcutUse();
	ClearShortcutSelection();
	Super::NativeDestruct();
}

void ULxShortcutBarWidget::BindBasicAttackSlot()
{
	TArray<ULxItemSlotData*> Slots;
	if (CharacterTransaction)
	{
		CharacterTransaction->OnAppearanceChanged.RemoveAll(this);
		CharacterTransaction->OnAppearanceChanged.AddUObject(this, &ThisClass::HandleEquipmentChanged);
		CharacterTransaction->GetAllEquipment(Slots);
	}
	HandleEquipmentChanged(Slots);
}

void ULxShortcutBarWidget::HandleEquipmentChanged(const TArray<ULxItemSlotData*>& Slots)
{
	ULxEquipment* Weapon = !Slots.IsEmpty() && Slots[0] ? Cast<ULxEquipment>(Slots[0]->GetItem()) : nullptr;
	if (Weapon && Weapon->GetHandSlotTag() != LxTag_Item_Equipment_Weapon) Weapon = nullptr;
	if (Weapon != BasicWeapon.Get())
	{
		CancelShortcutUse();
		ClearShortcutSelection();
		BasicWeapon = Weapon;
	}
	RequestUIRefresh();
}

bool ULxShortcutBarWidget::HasBasicAttack() const
{
	const APawn* Pawn = GetOwningPlayerPawn();
	const auto* Actions = Pawn ? Pawn->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	return BasicWeapon.IsValid() || (Actions && Actions->SupportsPunch());
}

void ULxShortcutBarWidget::SelectBasicAttack()
{
	if (!HasBasicAttack()) return;
	CancelShortcutUse();
	ClearShortcutSelection();
}

void ULxShortcutBarWidget::HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue)
{
	if (IsShortcutInputActionID(InInputActionID))
	{
		if (InValue.m_blValue)
		{
			HandleShortcutPressed(InInputActionID);
		}
		return;
	}

	if (InInputActionID == ELxInputActionID::ShortcutUse)
	{
		if (InValue.m_blValue)
		{
			BeginUseSelectedShortcut();
		}
		else
		{
			EndUseSelectedShortcut();
		}
		return;
	}

	if (InInputActionID == ELxInputActionID::ShortcutSwitch)
	{
		SelectShortcutByWheel(InValue.m_nVector1D);
	}
}

bool ULxShortcutBarWidget::BindShortcutItemGridInput(ULxItemGridWidget* InItemGridWidget, ELxInputActionID InInputActionID)
{
	if (!SetupShortcutItemGrid(InItemGridWidget, InInputActionID))
	{
		return false;
	}

	ShortcutGridMap.Add(InInputActionID, InItemGridWidget);

	const int32 TargetIndex = ShortcutInputActionToIndex(InInputActionID);
	if (TargetIndex >= 0)
	{
		OrderedShortcutGrids.SetNum(FMath::Max(OrderedShortcutGrids.Num(), TargetIndex + 1));
		OrderedShortcutGrids[TargetIndex] = InItemGridWidget;
	}

	RegisterShortcutInputActions();
	return true;
}

bool ULxShortcutBarWidget::SelectShortcutGrid(ULxItemGridWidget* InItemGridWidget)
{
	if (!InItemGridWidget || !InItemGridWidget->ItemIsVaild())
	{
		return false;
	}

	if (SelectedShortcutGrid == InItemGridWidget)
	{
		SelectedShortcutGrid->SetShortcutSelected(true);
		return true;
	}

	const auto* Pawn = GetOwningPlayerPawn();
	const auto* Weapon = Pawn ? Pawn->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	auto* Skill = InItemGridWidget->GetCurrentSkillItem();
	const bool bKeepHoldingSkill = bUsingSelectedShortcut && ActiveHeldCastModule && Skill
		&& !(Weapon && Weapon->IsBasicAttackSkill(Skill->ItemIDTag()));
	if (bKeepHoldingSkill && !StartOrSwitchHeldSkill(InItemGridWidget->GetCurrentSkillItem(), true))
	{
		// 失败时仍选中原技能，避免界面高亮和实际供能目标不一致。
		return false;
	}
	if (!bKeepHoldingSkill)
	{
		CancelShortcutUse();
	}
	if (SelectedShortcutGrid)
	{
		SelectedShortcutGrid->SetShortcutSelected(false);
	}

	if (BasicGrid) BasicGrid->SetShortcutSelected(false);
	SelectedShortcutGrid = InItemGridWidget;
	SelectedShortcutGrid->SetShortcutSelected(true);
	return true;
}

void ULxShortcutBarWidget::ClearShortcutSelection()
{
	EndUseSelectedShortcut();
	if (SelectedShortcutGrid)
	{
		SelectedShortcutGrid->SetShortcutSelected(false);
		SelectedShortcutGrid = nullptr;
	}
	if (BasicGrid) BasicGrid->SetShortcutSelected(HasBasicAttack());
}

bool ULxShortcutBarWidget::SelectShortcutByWheel(float InWheelValue)
{
	if (FMath::IsNearlyZero(InWheelValue))
	{
		return false;
	}

	return SelectShortcutByOffset(InWheelValue > 0.0f ? -1 : 1);
}

bool ULxShortcutBarWidget::BeginUseSelectedShortcut()
{
	if (bUsingSelectedShortcut)
	{
		// 输入分发与界面鼠标事件可能同时到达，同一次按住只提交一个开始请求。
		return true;
	}
	auto* Pawn = CharacterTransaction ? CharacterTransaction->GetOwner() : GetOwningPlayerPawn();
	auto* Weapon = Pawn ? Pawn->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!SelectedShortcutGrid)
	{
		bUsingSelectedShortcut = StartHeldBasicAttack(Weapon, FGameplayTag());
		return bUsingSelectedShortcut;
	}
	if (!SelectedShortcutGrid || !SelectedShortcutGrid->ItemIsVaild())
	{
		return false;
	}

	ULxItemBase* SelectedItem = SelectedShortcutGrid->GetCurrentItem();
	if (!SelectedItem)
	{
		return false;
	}

	static const FGameplayTag ArrowTag = FGameplayTag::RequestGameplayTag(TEXT("物品.材料.箭矢"));
	if (SelectedItem->ItemIDTag().MatchesTag(ArrowTag))
	{
		bUsingSelectedShortcut = Weapon && Weapon->HasBow() && StartHeldBasicAttack(Weapon, FGameplayTag());
		return bUsingSelectedShortcut;
	}

	if (SelectedItem->ItemType() != ELxItemType::Skill)
	{
		bUsingSelectedShortcut = SelectedShortcutGrid->UseItem();
		return bUsingSelectedShortcut;
	}

	if (Weapon && Weapon->IsBasicAttackSkill(SelectedItem->ItemIDTag()))
	{
		bUsingSelectedShortcut = StartHeldBasicAttack(Weapon, SelectedItem->ItemIDTag());
		return bUsingSelectedShortcut;
	}
	bUsingSelectedShortcut = StartOrSwitchHeldSkill(SelectedShortcutGrid->GetCurrentSkillItem(), false);
	return bUsingSelectedShortcut;
}

bool ULxShortcutBarWidget::StartHeldBasicAttack(ULxCharacterDataTransactionComponent* Actions, FGameplayTag Skill)
{
	if (!Actions || !Actions->BeginBasicAttack(Skill)) return false;
	ActiveBasicAttack = Actions;
	return true;
}

void ULxShortcutBarWidget::StopHeldBasicAttack()
{
	auto* Actions = ActiveBasicAttack.Get();
	ActiveBasicAttack.Reset();
	if (Actions) Actions->EndBasicAttack();
}

bool ULxShortcutBarWidget::EndUseSelectedShortcut()
{
	StopHeldBasicAttack();
	if (ActiveHeldCastModule)
	{
		ActiveHeldCastModule->StopHeldSkillCast();
		ActiveHeldCastModule = nullptr;
	}

	bUsingSelectedShortcut = false;
	return true;
}

void ULxShortcutBarWidget::CancelShortcutUse()
{
	if (auto* Actions = ActiveBasicAttack.Get()) Actions->CancelCombatAction();
	ActiveBasicAttack.Reset();
	ULxCharacterDataTransactionComponent* Previous = ActiveHeldCastModule;
	ActiveHeldCastModule = nullptr;
	bUsingSelectedShortcut = false;
	if (Previous) Previous->StopHeldSkillCast(true);
}

bool ULxShortcutBarWidget::SetupShortcutItemGrid(ULxItemGridWidget* InItemGridWidget, ELxInputActionID InInputActionID)
{
	if (!InItemGridWidget || !IsShortcutInputActionID(InInputActionID))
	{
		return false;
	}

	AActor* Character = InItemGridWidget->CharacterTransaction
		? InItemGridWidget->CharacterTransaction->GetOwner() : InItemGridWidget->GetOwningPlayerPawn();
	ULxCharacterSaveComponent* Save = Character ? Character->FindComponentByClass<ULxCharacterSaveComponent>() : nullptr;
	ULxItemSlotData* ShortcutSlot = Save ? Save->GetShortcutSlot(ShortcutInputActionToIndex(InInputActionID)) : nullptr;
	if (!ShortcutSlot)
	{
		ShortcutSlot = NewObject<ULxItemSlotData>(InItemGridWidget);
		ShortcutSlot->InitItemSlot(ELxItemSlotType::Shortcut);
	}

	ULxItemUIData* ItemUIData = NewObject<ULxItemUIData>(InItemGridWidget);
	ItemUIData->m_pSlotData = ShortcutSlot;

	InItemGridWidget->NativeOnListItemObjectSet(ItemUIData);
	return true;
}

FKey ULxShortcutBarWidget::GetShortcutUseKey() const
{
	if (UGameInstance* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (const ULxPlayerSettingsSubsystem* Settings = Instance->GetSubsystem<ULxPlayerSettingsSubsystem>())
			return Settings->GetEffectiveKey(ELxInputActionID::ShortcutUse);
	}
	const FLxInputActionInfo* Info = LxInputActionConfig::GetInputActionInfo(ELxInputActionID::ShortcutUse);
	return Info ? Info->DefaultKey : FKey();
}

FReply ULxShortcutBarWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == GetShortcutUseKey())
	{
		return BeginUseSelectedShortcut() ? FReply::Handled().CaptureMouse(TakeWidget()) : FReply::Unhandled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULxShortcutBarWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == GetShortcutUseKey())
	{
		return EndUseSelectedShortcut() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
	}

	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

void ULxShortcutBarWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	if (ActiveBasicAttack.IsValid()) EndUseSelectedShortcut();
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

FReply ULxShortcutBarWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return SelectShortcutByWheel(InMouseEvent.GetWheelDelta()) ? FReply::Handled() : Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
}

void ULxShortcutBarWidget::RegisterShortcutInputActions()
{
	if (CharacterTransaction)
		CharacterTransaction->ShortcutReceiver.BindUObject(this, &ThisClass::HandleInputValue);
}

bool ULxShortcutBarWidget::HandleShortcutPressed(ELxInputActionID InInputActionID)
{
	ULxItemGridWidget* ShortcutGrid = GetShortcutGridByInputAction(InInputActionID);
	if (!ShortcutGrid || !ShortcutGrid->ItemIsVaild())
	{
		return false;
	}

	switch (ShortcutGrid->GetItemType())
	{
	case ELxItemType::Skill:
		if (SelectedShortcutGrid == ShortcutGrid && HasBasicAttack())
		{
			SelectBasicAttack();
			return true;
		}
		return SelectShortcutGrid(ShortcutGrid);
	case ELxItemType::Material:
		return SelectShortcutGrid(ShortcutGrid);
	case ELxItemType::Consumable:
		return ShortcutGrid->UseItem();
	default:
		return false;
	}
}

bool ULxShortcutBarWidget::SelectShortcutByOffset(int32 InOffset)
{
	if (OrderedShortcutGrids.IsEmpty() || InOffset == 0)
	{
		return false;
	}

	// 显示顺序为普攻、1 至 9、0；编号槽的绑定和持久化索引保持原义。
	constexpr int32 Numbered = ULxCharacterSaveComponent::ShortcutSlotCount;
	constexpr int32 Total = Numbered + 1;
	const int32 KeyIndex = GetShortcutGridIndex(SelectedShortcutGrid);
	const int32 Current = KeyIndex == INDEX_NONE ? 0 : (KeyIndex == 0 ? Numbered : KeyIndex);
	for (int32 Step = 1; Step <= Total; ++Step)
	{
		const int32 Position = (Current + InOffset * Step + Total) % Total;
		if (Position == 0)
		{
			if (!HasBasicAttack()) continue;
			SelectBasicAttack();
			return true;
		}
		const int32 Index = Position % Numbered;
		auto* Grid = OrderedShortcutGrids.IsValidIndex(Index) ? OrderedShortcutGrids[Index].Get() : nullptr;
		if (Grid && Grid->ItemIsVaild()) return SelectShortcutGrid(Grid);
	}

	return false;
}

bool ULxShortcutBarWidget::StartOrSwitchHeldSkill(ULxSkillItem* InSkillItem, const bool bSwitchSkill)
{
	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwningPlayerPawn());
	ULxCharacterDataTransactionComponent* CastModule = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!InSkillItem || !CastModule)
	{
		return false;
	}

	FLxSkillCastContext Context = CastModule->MakeSkillCastContext(InSkillItem);
	if (const ALxPlayerCharacter* Player = Cast<ALxPlayerCharacter>(Character))
	{
		if (ULxCharacterDataTransactionComponent* Aim = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>())
		{
			Context = Aim->MakeAimSkillCastContext(InSkillItem);
		}
	}
	// 自制技能按一次释放一发，正式生效时一次结算整个配方的魔力费用。
	if (InSkillItem->GetRuneSkillId().IsValid())
	{
		if (bSwitchSkill)
		{
			EndUseSelectedShortcut();
			return true;
		}
		return CastModule->ReleaseSkillItemDirectly(InSkillItem, Context);
	}
	const bool bToggle = InSkillItem->GetSkillItemInformation().SkillFlow
		&& InSkillItem->GetSkillItemInformation().SkillFlow->ReleaseType == ELxSkillReleaseType::Toggle;
	if (bToggle && bSwitchSkill)
	{
		EndUseSelectedShortcut();
		return true;
	}
	const bool bAccepted = bSwitchSkill
		? CastModule->SwitchHeldSkillItem(InSkillItem, Context)
		: CastModule->StartHeldSkillItem(InSkillItem, Context);
	if (bAccepted)
	{
		ActiveHeldCastModule = bToggle ? nullptr : CastModule;
	}
	return bAccepted;
}

ULxItemGridWidget* ULxShortcutBarWidget::GetShortcutGridByInputAction(ELxInputActionID InInputActionID) const
{
	return ShortcutGridMap.FindRef(InInputActionID);
}

int32 ULxShortcutBarWidget::GetShortcutGridIndex(ULxItemGridWidget* InItemGridWidget) const
{
	if (!InItemGridWidget)
	{
		return INDEX_NONE;
	}

	for (int32 Index = 0; Index < OrderedShortcutGrids.Num(); ++Index)
	{
		if (OrderedShortcutGrids[Index] == InItemGridWidget)
		{
			return Index;
		}
	}

	return INDEX_NONE;
}

bool ULxShortcutBarWidget::IsShortcutInputActionID(ELxInputActionID InInputActionID)
{
	return InInputActionID >= ELxInputActionID::Shortcut0
		&& InInputActionID <= ELxInputActionID::Shortcut9;
}

void ULxShortcutBarWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	ULxEquipment* Weapon = Cast<ULxEquipment>(BasicWeapon.Get());
	if (BasicGrid)
	{
		BasicGrid->SetStaticItemPreview(Weapon ? Weapon->ItemIDTag() : FGameplayTag());
		BasicGrid->SetShortcutSelected(HasBasicAttack() && !SelectedShortcutGrid);
	}
	if (BasicButton)
	{
		BasicButton->SetIsEnabled(HasBasicAttack());
		BasicButton->SetToolTipText(FText::FromString(Weapon ? TEXT("武器普攻") : TEXT("徒手普攻")));
	}
}
