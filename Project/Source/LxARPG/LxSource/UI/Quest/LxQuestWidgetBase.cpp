#include "LxQuestWidgetBase.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "LxARPG/LxSource/Model/Quest/Logic/LxQuestStaticDataModule.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/StaticDataSystem/LxGlobalStaticDataManager.h"

void ULxQuestWidgetBase::UpdateUIComponents(ULxCharacterDataTransactionComponent* Component)
{
	UnbindQuestEvents();
	Super::UpdateUIComponents(Component);
	BindQuestEvents();
	HandleQuestProgressChanged();
}

void ULxQuestWidgetBase::NativeConstruct()
{
	Super::NativeConstruct();
	BindQuestEvents();
	HandleQuestProgressChanged();
}

void ULxQuestWidgetBase::NativeDestruct()
{
	UnbindQuestEvents();
	Super::NativeDestruct();
}

void ULxQuestWidgetBase::BindQuestEvents()
{
	if (CharacterTransaction)
	{
		if (!CharacterTransaction->OnQuestProgressChanged.IsBoundToObject(this))
		{
			CharacterTransaction->OnQuestProgressChanged.AddUObject(this, &ULxQuestWidgetBase::HandleQuestProgressChanged);
		}
	}
}

void ULxQuestWidgetBase::UnbindQuestEvents()
{
	if (CharacterTransaction)
	{
		CharacterTransaction->OnQuestProgressChanged.RemoveAll(this);
	}
}

void ULxQuestWidgetBase::HandleQuestProgressChanged()
{
	QuestSnapshot = CharacterTransaction ? CharacterTransaction->GetAllQuestRecords()
		: TArray<FLxQuestRuntimeRecord>();
	RequestUIRefresh();
}

void ULxQuestWidgetBase::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	RefreshQuestDisplay();
}

TArray<FLxQuestDetailViewData> ULxQuestWidgetBase::ReadQuestDetails() const
{
	TArray<FLxQuestDetailViewData> Result;
	if (!CharacterTransaction)
	{
		return Result;
	}
	ULxGameInstanceSubsystem* Subsystem = ULxGameInstanceSubsystem::GetInstance(GetWorld());
	ULxGlobalStaticDataManager* Manager = Subsystem ? Subsystem->GetGlobalStaticDataManager() : nullptr;
	ULxQuestStaticDataModule* QuestData = Manager ? Manager->GetQuestStaticDataModule() : nullptr;
	for (const FLxQuestRuntimeRecord& Record : QuestSnapshot)
	{
		if (Record.State == ELxQuestRuntimeState::NotAccepted)
		{
			continue;
		}
		FLxQuestDetailViewData& Detail = Result.AddDefaulted_GetRef();
		Detail.Progress = Record;
		Detail.bHasDefinition = QuestData && QuestData->GetQuestNode(Record.QuestSeriesId, Record.QuestId, Detail.Definition);
	}
	Result.StableSort([](const FLxQuestDetailViewData& A, const FLxQuestDetailViewData& B)
	{
		// 枚举数值顺序不同于展示顺序，可提交必须优先。
		const auto Rank = [](ELxQuestRuntimeState State)
		{
			return State == ELxQuestRuntimeState::ReadyToSubmit ? 0 : (State == ELxQuestRuntimeState::InProgress ? 1 : 2);
		};
		return Rank(A.Progress.State) < Rank(B.Progress.State);
	});
	return Result;
}
