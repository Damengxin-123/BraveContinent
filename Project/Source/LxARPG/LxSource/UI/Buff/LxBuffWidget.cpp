#include "LxBuffWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "LxARPG/LxSource/Model/Buff/DataType/LxBuff.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"

void ULxBuffWidget::UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction)
{
	BindTransaction(InTransaction);
	Super::UpdateUIComponents(InTransaction);
	RefreshBuffList();
}

void ULxBuffWidget::NativeDestruct()
{
	UnbindTransaction();
	Super::NativeDestruct();
}

void ULxBuffWidget::RefreshBuffList()
{
	if (CharacterTransaction == nullptr)
	{
		m_vBuffList.Reset();
		RequestUIRefresh();
		return;
	}

	TArray<ULxBuff*> BuffList;
	if (bOnlyShowDisplayBuffs)
	{
		CharacterTransaction->GetActiveBuffs(BuffList);
	}
	else
	{
		CharacterTransaction->GetActiveBuffs(BuffList);
	}

	m_vBuffList.Reset();
	for (ULxBuff* BuffLogic : BuffList)
	{
		if (BuffLogic != nullptr && BuffLogic->IsBuffValid())
		{
			m_vBuffList.Add(BuffLogic);
		}
	}

	RequestUIRefresh();
}

TArray<UObject*> ULxBuffWidget::GetBuffUIDataList()
{
	TArray<UObject*> BuffUIDataList;
	for (UObject* BuffUIData : m_vBuffUIDataList)
	{
		if (BuffUIData != nullptr)
		{
			BuffUIDataList.Add(BuffUIData);
		}
	}
	return BuffUIDataList;
}

TArray<ULxItemSlotData*> ULxBuffWidget::GetBuffSlotList() const
{
	TArray<ULxItemSlotData*> BuffSlotList;
	for (ULxItemSlotData* BuffSlot : m_vBuffSlotList)
	{
		if (BuffSlot != nullptr)
		{
			BuffSlotList.Add(BuffSlot);
		}
	}
	return BuffSlotList;
}

void ULxBuffWidget::BindTransaction(ULxCharacterDataTransactionComponent* InTransaction)
{
	if (CharacterTransaction == InTransaction)
	{
		return;
	}

	UnbindTransaction();
	CharacterTransaction = InTransaction;

	if (CharacterTransaction == nullptr)
	{
		return;
	}

	CharacterTransaction->OnBuffChanged.RemoveAll(this);
	CharacterTransaction->OnBuffChanged.AddUObject(this, &ULxBuffWidget::HandleTransactionBuffChanged);
}

void ULxBuffWidget::UnbindTransaction()
{
	if (CharacterTransaction == nullptr)
	{
		return;
	}

	CharacterTransaction->OnBuffChanged.RemoveAll(this);
	CharacterTransaction = nullptr;
}

void ULxBuffWidget::RebuildBuffSlots()
{
	m_vBuffSlotList.Reset();

	for (int32 Index = 0; Index < m_vBuffList.Num(); ++Index)
	{
		ULxBuff* BuffLogic = m_vBuffList[Index];
		if (BuffLogic == nullptr || !BuffLogic->IsBuffValid())
		{
			continue;
		}

		ULxItemSlotData* BuffSlot = NewObject<ULxItemSlotData>(this);
		BuffSlot->InitItemSlot(ELxItemSlotType::BuffDisplay, LxTag_Item_Buff, BuffLogic);
		m_vBuffSlotList.Add(BuffSlot);
	}
}

TArray<UObject*> ULxBuffWidget::BuildBuffUIDataList()
{
	m_vBuffUIDataList.Reset();

	TArray<UObject*> BuffUIDataList;
	for (ULxItemSlotData* BuffSlot : m_vBuffSlotList)
	{
		if (BuffSlot == nullptr)
		{
			continue;
		}

		ULxItemUIData* BuffUIData = NewObject<ULxItemUIData>(this);
		BuffUIData->m_pSlotData = BuffSlot;
		m_vBuffUIDataList.Add(BuffUIData);
		BuffUIDataList.Add(BuffUIData);
	}

	return BuffUIDataList;
}

void ULxBuffWidget::NotifyBuffListUpdated()
{
	TArray<UObject*> BuffUIDataList = BuildBuffUIDataList();
	OnBuffUIDataListUpdated.Broadcast(BuffUIDataList);
	OnBuffListUpdated(BuffUIDataList);
}

void ULxBuffWidget::HandleTransactionBuffChanged(const TArray<ULxBuff*>& BuffList)
{
	if (bOnlyShowDisplayBuffs)
	{
		RefreshBuffList();
		return;
	}

	m_vBuffList.Reset();
	for (ULxBuff* BuffLogic : BuffList)
	{
		if (BuffLogic != nullptr && BuffLogic->IsBuffValid())
		{
			m_vBuffList.Add(BuffLogic);
		}
	}

	RequestUIRefresh();
}

void ULxBuffWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	RebuildBuffSlots();
	NotifyBuffListUpdated();
}
