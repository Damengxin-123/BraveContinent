#include "LxSkillBackpackWidget.h"

#include "Components/Button.h"
#include "Components/ListView.h"
#include "LxSkillDetailWidget.h"
#include "LxRuneAssemblerWidget.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"

void ULxSkillBackpackWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (auto* List = Cast<UListView>(GetWidgetFromName(TEXT("技能列表"))))
	{
		List->OnItemSelectionChanged().RemoveAll(this);
		List->OnItemSelectionChanged().AddUObject(this, &ThisClass::HandleSkillSelectionChanged);
	}
	RestoreSkillSelection();
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("新建技能"))))
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenNewRuneSkill);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询全部"))))
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::ShowAllSkills);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询投射物"))); Button && !Button->OnClicked.IsBound())
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleProjectileCategoryClicked);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询范围"))); Button && !Button->OnClicked.IsBound())
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleAreaCategoryClicked);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询光环"))); Button && !Button->OnClicked.IsBound())
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleAuraCategoryClicked);
}

void ULxSkillBackpackWidget::OpenNewRuneSkill()
{
	if (OpenRuneAssembler(FGuid())) ShowAllSkills();
}

bool ULxSkillBackpackWidget::EditRuneSkill(FGuid RuneSkillId)
{
	return RuneSkillId.IsValid() && OpenRuneAssembler(RuneSkillId);
}

bool ULxSkillBackpackWidget::OpenRuneAssembler(FGuid Id)
{
	if (auto* Active = ActiveRuneAssembler.Get(); Active && Active->GetParent()) return true;
	auto* Character = Cast<ALxBaseCharacter>(GetOwningPlayerPawn());
	auto* Backpack = Character ? Character->GetSkillBackpackComponent() : nullptr;
	auto* Manager = GetOwningUIManager();
	if (!Manager)
	{
		if (const auto* Role = GetOwningRoleWindow()) Manager = Role->GetOwningUIManager();
	}
	// 嵌套背包的旧设计器模板可能保留空覆盖，此时读取背包蓝图本身的布局配置。
	const auto* Defaults = GetClass()->GetDefaultObject<ULxSkillBackpackWidget>();
	const TSubclassOf<ULxRuneAssemblerWidget> AssemblerClass = RuneAssemblerClass
		? RuneAssemblerClass : Defaults->RuneAssemblerClass;
	if (!Backpack || !Manager || !AssemblerClass) return false;
	auto* Assembler = CreateWidget<ULxRuneAssemblerWidget>(GetOwningPlayer(), AssemblerClass);
	if (!Assembler || !Assembler->BeginAssembly(Backpack, Id) || !Manager->MountRoleWindow(Assembler, true)) return false;
	ActiveRuneAssembler = Assembler;
	return true;
}

void ULxSkillBackpackWidget::HandleProjectileCategoryClicked()
{
	if (ProjectileCategoryTag.IsValid()) SwitchSkillTag(ProjectileCategoryTag);
}

void ULxSkillBackpackWidget::HandleAreaCategoryClicked()
{
	if (AreaCategoryTag.IsValid()) SwitchSkillTag(AreaCategoryTag);
}

void ULxSkillBackpackWidget::HandleAuraCategoryClicked()
{
	if (AuraCategoryTag.IsValid()) SwitchSkillTag(AuraCategoryTag);
}

void ULxSkillBackpackWidget::UpdateUIComponents(ULxCharacterDataTransferComponent* CharacterDataTransferComponent)
{
	BindDataTransferComponent(CharacterDataTransferComponent);
	Super::UpdateUIComponents(CharacterDataTransferComponent);
	UpdateSkillBackpack();
}

void ULxSkillBackpackWidget::NativeDestruct()
{
	if (auto* Assembler = ActiveRuneAssembler.Get()) Assembler->CloseUIDisplay();
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("新建技能"))))
		Button->OnClicked.RemoveDynamic(this, &ThisClass::OpenNewRuneSkill);
	if (auto* List = Cast<UListView>(GetWidgetFromName(TEXT("技能列表")))) List->OnItemSelectionChanged().RemoveAll(this);
	ShowSkillDetails(nullptr);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询全部")))) Button->OnClicked.RemoveDynamic(this, &ThisClass::ShowAllSkills);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询投射物")))) Button->OnClicked.RemoveDynamic(this, &ThisClass::HandleProjectileCategoryClicked);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询范围")))) Button->OnClicked.RemoveDynamic(this, &ThisClass::HandleAreaCategoryClicked);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询光环")))) Button->OnClicked.RemoveDynamic(this, &ThisClass::HandleAuraCategoryClicked);
	UnbindDataTransferComponent();
	Super::NativeDestruct();
}

TArray<UObject*> ULxSkillBackpackWidget::GetSkillUIDataList()
{
	TArray<UObject*> SkillUIDataList;
	for (ULxItemSlotData* SkillSlot : SkillSlotList)
	{
		ULxItemUIData* SkillUIData = NewObject<ULxItemUIData>(this);
		SkillUIData->m_pSlotData = SkillSlot;
		SkillUIDataList.Add(SkillUIData);
	}
	return SkillUIDataList;
}

void ULxSkillBackpackWidget::SwitchSkillTag(FGameplayTag NewSkillTag)
{
	CurrentSkillTagFilter = NewSkillTag;
	UpdateSkillBackpack();
}

void ULxSkillBackpackWidget::UpdateSkillBackpack()
{
	if (m_pCharacterDataTransferComponent == nullptr)
	{
		SkillSlotList.Reset();
		{
			TGuardValue<bool> Guard(bRestoringSkillSelection, true);
			OnSkillListUpdated(GetSkillUIDataList());
		}
		RestoreSkillSelection();
		return;
	}

	TArray<ULxItemSlotData*> SkillSlots;
	if (CurrentSkillTagFilter.IsValid())
	{
		m_pCharacterDataTransferComponent->QuerySkillBackpackSlotsByTag(CurrentSkillTagFilter, SkillSlots);
	}
	else
	{
		m_pCharacterDataTransferComponent->GetAllSkillBackpackSlots(SkillSlots);
	}
	HandleSkillSlotsChanged(SkillSlots);
}

void ULxSkillBackpackWidget::BindDataTransferComponent(ULxCharacterDataTransferComponent* InDataTransferComponent)
{
	if (m_pCharacterDataTransferComponent == InDataTransferComponent)
	{
		return;
	}

	UnbindDataTransferComponent();
	m_pCharacterDataTransferComponent = InDataTransferComponent;

	if (m_pCharacterDataTransferComponent == nullptr)
	{
		return;
	}

	m_pCharacterDataTransferComponent->OnSkillBackpackChanged.RemoveAll(this);
	m_pCharacterDataTransferComponent->OnSkillBackpackChanged.AddUObject(this, &ULxSkillBackpackWidget::HandleSkillSlotsChanged);
}

void ULxSkillBackpackWidget::UnbindDataTransferComponent()
{
	if (m_pCharacterDataTransferComponent == nullptr)
	{
		return;
	}

	m_pCharacterDataTransferComponent->OnSkillBackpackChanged.RemoveAll(this);
	m_pCharacterDataTransferComponent = nullptr;
}

void ULxSkillBackpackWidget::HandleSkillSlotsChanged(const TArray<ULxItemSlotData*>& SkillSlots)
{
	SkillSlotList.Reset();
	if (CurrentSkillTagFilter.IsValid() && m_pCharacterDataTransferComponent)
	{
		TArray<ULxItemSlotData*> FilteredSlots;
		m_pCharacterDataTransferComponent->QuerySkillBackpackSlotsByTag(CurrentSkillTagFilter, FilteredSlots);
		for (ULxItemSlotData* SlotData : FilteredSlots)
		{
			SkillSlotList.Add(SlotData);
		}
	}
	else
	{
		for (ULxItemSlotData* SlotData : SkillSlots)
		{
			SkillSlotList.Add(SlotData);
		}
	}
	{
		TGuardValue<bool> Guard(bRestoringSkillSelection, true);
		OnSkillListUpdated(GetSkillUIDataList());
	}
	RestoreSkillSelection();
}

void ULxSkillBackpackWidget::ShowSkillDetails(UObject* SkillUIData)
{
	const auto* Data = Cast<ULxItemUIData>(SkillUIData);
	SelectedSkillSlot = Data ? Data->m_pSlotData : nullptr;
	auto* Skill = SelectedSkillSlot ? Cast<ULxSkillItem>(SelectedSkillSlot->GetItem()) : nullptr;
	if (auto* Detail = Cast<ULxSkillDetailWidget>(GetWidgetFromName(TEXT("技能详情")))) Detail->SetSkill(Skill);
}

void ULxSkillBackpackWidget::HandleSkillSelectionChanged(UObject* Item)
{
	if (!bRestoringSkillSelection) ShowSkillDetails(Item);
}

void ULxSkillBackpackWidget::RestoreSkillSelection()
{
	auto* List = Cast<UListView>(GetWidgetFromName(TEXT("技能列表")));
	if (List && SelectedSkillSlot && SkillSlotList.Contains(SelectedSkillSlot))
	{
		for (UObject* Item : List->GetListItems())
			if (const auto* Data = Cast<ULxItemUIData>(Item); Data && Data->m_pSlotData == SelectedSkillSlot)
			{
				List->SetSelectedItem(Item);
				ShowSkillDetails(Item);
				return;
			}
	}
	if (List) List->ClearSelection();
	ShowSkillDetails(nullptr);
}
