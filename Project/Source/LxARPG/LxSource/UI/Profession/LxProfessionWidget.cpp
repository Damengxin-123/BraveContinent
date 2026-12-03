#include "LxProfessionWidget.h"

#include "LxProfessionUIData.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "LxARPG/LxSource/Model/Profession/Logic/LxProfessionDefinition.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ListView.h"
#include "Components/ScrollBox.h"
#include "LxProfessionLevelNodeWidget.h"
#include "LxARPG/LxSource/Core/Tools/LxAttributeValueTool.h"

void ULxProfessionWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BindDataTransferComponent(m_pCharacterDataTransferComponent);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询战斗职业")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::ShowCombatProfessions);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询采集职业")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::ShowGatheringProfessions);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("查询制造职业")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::ShowCraftingProfessions);
	RefreshProfessionList();
}

void ULxProfessionWidget::ShowCombatProfessions() { SetProfessionTypeFilter(ELxProfessionType::Combat); }
void ULxProfessionWidget::ShowGatheringProfessions() { SetProfessionTypeFilter(ELxProfessionType::Gathering); }
void ULxProfessionWidget::ShowCraftingProfessions() { SetProfessionTypeFilter(ELxProfessionType::Crafting); }

void ULxProfessionWidget::SetProfessionTypeFilter(ELxProfessionType Type)
{
	ProfessionTypeFilter = Type; SelectedProfessionIDTag = FGameplayTag(); RefreshProfessionList();
	if (auto* Scroll = Cast<UScrollBox>(GetWidgetFromName(TEXT("职业详情整体浏览")))) Scroll->ScrollToStart();
}

void ULxProfessionWidget::LearnSelectedProfession()
{
	// 旧蓝图仍可能引用此节点，面板仅刷新显示。
	RefreshProfessionList();
}

void ULxProfessionWidget::RefreshProfessionPresentation()
{
	const auto* Data = SelectedProfessionUIData.Get();
	// 此处只更新数据和状态，控件的层次、字体、颜色与尺寸均在蓝图中配置。
	const auto SetText = [this](const TCHAR* Name, const FString& Value)
	{
		if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(Name))) Text->SetText(FText::FromString(Value));
	};
	SetText(TEXT("详情职业名称"), Data && Data->ProfessionDefinition ? Data->ProfessionDefinition->GetProfessionBaseInfo().ProfessionName.Text.ToString() : TEXT("选择一个职业"));
	const TCHAR* Category = ProfessionTypeFilter == ELxProfessionType::Combat ? TEXT("战斗") : ProfessionTypeFilter == ELxProfessionType::Gathering ? TEXT("采集") : ProfessionTypeFilter == ELxProfessionType::Crafting ? TEXT("生产") : TEXT("全部");
	SetText(TEXT("职业数量"), FString::Printf(TEXT("%s · %d 个职业"), Category, ProfessionListUIDataList.Num()));
	const bool bMax = Data && Data->bLearned && Data->CurrentLevel >= Data->MaxLevel;
	const float Required = Data && Data->ProfessionDefinition ? Data->ProfessionDefinition->GetRequiredExperienceForNextLevel(Data->CurrentLevel) : 0.f;
	SetText(TEXT("职业等级摘要"), Data ? FString::Printf(TEXT("当前等级  %d / %d"), Data->CurrentLevel, Data->MaxLevel) : TEXT("尚未选择"));
	SetText(TEXT("职业经验摘要"), !Data ? TEXT("") : bMax ? TEXT("已达到最高等级")
		: FString::Printf(TEXT("经验 %.0f / %.0f"), Data->CurrentExperience, Required));
	SetText(TEXT("职业空状态"), ProfessionListUIDataList.IsEmpty() ? TEXT("此分类暂无已学习职业") : TEXT("选择职业查看成长与加成"));
	const auto* Details = SelectedProfessionDetailUIData.Get();
	const bool bRequirements = Details && Details->bHasRequirementDisplayText;
	const bool bInfluences = Details && Details->bHasInfluenceDisplayText;
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("详情职业描述")))) Text->SetText(Data ? Data->ProfessionDescription : FText::GetEmpty());
	SetText(TEXT("详情职业分类"), FString(Category) + TEXT("职业"));
	if (auto* Icon = Cast<UImage>(GetWidgetFromName(TEXT("详情职业图标"))))
	{
		Icon->SetBrushFromTexture(Data ? Data->ProfessionIconTexture.Get() : nullptr, false);
		Icon->SetVisibility(Data && Data->ProfessionIconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (auto* Text = Cast<URichTextBlock>(GetWidgetFromName(TEXT("职业需求表"))))
		Text->SetText(bRequirements ? Details->RequirementDisplayText : FText::FromString(TEXT("无前置要求")));
	if (auto* Text = Cast<URichTextBlock>(GetWidgetFromName(TEXT("职业影响表"))))
		Text->SetText(bInfluences ? Details->InfluenceDisplayText : FText::FromString(TEXT("当前未受其他职业影响")));
	// 原蓝图会折叠空关系，新布局保留两栏以显示明确的无条件说明。
	for (const TCHAR* Name : {TEXT("职业需求标题"), TEXT("职业需求表"), TEXT("职业影响标题"), TEXT("职业影响表")})
		if (auto* Widget = GetWidgetFromName(Name)) Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
	SetText(TEXT("职业经验百分比"), FString::Printf(TEXT("%.1f%%"), bMax ? 100.f : Data && Required > 0.f ? FMath::Clamp(Data->CurrentExperience / Required * 100.f, 0.f, 100.f) : 0.f));
	const TCHAR* TabNames[] = {TEXT("战斗分类选中"), TEXT("采集分类选中"), TEXT("生产分类选中")};
	const ELxProfessionType Types[] = {ELxProfessionType::Combat, ELxProfessionType::Gathering, ELxProfessionType::Crafting};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TabNames); ++Index)
		if (auto* Mark = GetWidgetFromName(TabNames[Index])) Mark->SetVisibility(Types[Index] == ProfessionTypeFilter ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Button = GetWidgetFromName(TEXT("学习职业按钮"))) Button->SetVisibility(ESlateVisibility::Collapsed);
	if (auto* Bar = Cast<UProgressBar>(GetWidgetFromName(TEXT("职业总经验进度"))))
		Bar->SetPercent(bMax ? 1.f : Data && Required > 0.f ? FMath::Clamp(Data->CurrentExperience / Required, 0.f, 1.f) : 0.f);
}

void ULxProfessionWidget::UpdateUIComponents(ULxCharacterDataTransferComponent* CharacterDataTransferComponent)
{
	BindDataTransferComponent(CharacterDataTransferComponent);
	Super::UpdateUIComponents(CharacterDataTransferComponent);
	RefreshProfessionList();
}

void ULxProfessionWidget::NativeDestruct()
{
	// 窗口移出界面时解绑事件，保留角色引用供再次构造时重新绑定。
	auto* PreviousData = m_pCharacterDataTransferComponent.Get();
	UnbindDataTransferComponent();
	m_pCharacterDataTransferComponent = PreviousData;
	Super::NativeDestruct();
}

void ULxProfessionWidget::RefreshProfessionList()
{
	ProfessionListUIDataList.Reset();
	SelectedProfessionUIData = nullptr;

	if (m_pCharacterDataTransferComponent == nullptr)
	{
		SelectedProfessionIDTag = FGameplayTag();
		NotifyProfessionListUpdated();
		RefreshSelectedProfessionLevelList();
		return;
	}

	// 按职业体系的配置顺序展示，列表项仅为当前角色已学习的职业构建。
	TArray<ULxProfessionDefinition*> ProfessionDefinitions;
	m_pCharacterDataTransferComponent->GetAllProfessionDefinitions(ProfessionDefinitions);

	for (ULxProfessionDefinition* ProfessionDefinition : ProfessionDefinitions)
	{
		if (!ProfessionDefinition || (ProfessionTypeFilter != ELxProfessionType::None && ProfessionDefinition->GetProfessionType() != ProfessionTypeFilter))
		{
			continue;
		}

		if (ULxProfessionListItemUIData* UIData = BuildProfessionListItemUIData(ProfessionDefinition))
		{
			ProfessionListUIDataList.Add(UIData);
			if (UIData->bSelected)
			{
				SelectedProfessionUIData = UIData;
			}
		}
	}

	if (SelectedProfessionUIData == nullptr && !ProfessionListUIDataList.IsEmpty())
	{
		ULxProfessionListItemUIData* FirstUIData = Cast<ULxProfessionListItemUIData>(ProfessionListUIDataList[0]);
		if (FirstUIData != nullptr)
		{
			SelectedProfessionIDTag = FirstUIData->ProfessionIDTag;
			FirstUIData->bSelected = true;
			SelectedProfessionUIData = FirstUIData;
		}
	}
	else if (SelectedProfessionUIData == nullptr)
	{
		SelectedProfessionIDTag = FGameplayTag();
	}

	NotifyProfessionListUpdated();
	RefreshSelectedProfessionLevelList();
}

void ULxProfessionWidget::RefreshSelectedProfessionLevelList()
{
	ProfessionLevelUIDataList.Reset();

	if (m_pCharacterDataTransferComponent == nullptr || !SelectedProfessionIDTag.IsValid())
	{
		NotifyProfessionLevelListUpdated();
		NotifySelectedProfessionUpdated();
		return;
	}

	ULxProfessionDefinition* ProfessionDefinition = m_pCharacterDataTransferComponent->GetProfessionDefinition(SelectedProfessionIDTag);
	if (ProfessionDefinition == nullptr)
	{
		NotifyProfessionLevelListUpdated();
		NotifySelectedProfessionUpdated();
		return;
	}

	FLxProfessionRuntimeData ProfessionRuntimeData;
	m_pCharacterDataTransferComponent->GetProfessionRuntimeData(SelectedProfessionIDTag, ProfessionRuntimeData);

	const int32 MaxLevel = ProfessionDefinition->GetMaxLevel();
	for (int32 Level = 1; Level <= MaxLevel; ++Level)
	{
		if (ULxProfessionLevelNodeUIData* UIData = BuildProfessionLevelNodeUIData(ProfessionDefinition, ProfessionRuntimeData, Level))
		{
			ProfessionLevelUIDataList.Add(UIData);
		}
	}

	NotifyProfessionLevelListUpdated();
	NotifySelectedProfessionUpdated();
}

void ULxProfessionWidget::SelectProfession(FGameplayTag InProfessionIDTag)
{
	if (!InProfessionIDTag.IsValid() || SelectedProfessionIDTag == InProfessionIDTag)
	{
		return;
	}

	SelectedProfessionIDTag = InProfessionIDTag;
	RefreshProfessionList();
	if (auto* Scroll = Cast<UScrollBox>(GetWidgetFromName(TEXT("职业详情整体浏览")))) Scroll->ScrollToStart();
}

void ULxProfessionWidget::SelectProfessionByListItemData(ULxProfessionListItemUIData* InProfessionListItemData)
{
	if (InProfessionListItemData == nullptr)
	{
		return;
	}

	SelectProfession(InProfessionListItemData->ProfessionIDTag);
}

void ULxProfessionWidget::SelectProfessionByListItemObject(UObject* InListItemObject)
{
	SelectProfessionByListItemData(Cast<ULxProfessionListItemUIData>(InListItemObject));
}

void ULxProfessionWidget::SetOnlyShowLearnedProfessions(bool)
{
	// 保留旧蓝图节点，职业面板始终只显示已学习的职业。
}

TArray<UObject*> ULxProfessionWidget::GetProfessionListUIData() const
{
	TArray<UObject*> OutUIDataList;
	OutUIDataList.Reserve(ProfessionListUIDataList.Num());
	for (UObject* UIData : ProfessionListUIDataList)
	{
		OutUIDataList.Add(UIData);
	}
	return OutUIDataList;
}

TArray<UObject*> ULxProfessionWidget::GetProfessionLevelListUIData() const
{
	TArray<UObject*> OutUIDataList;
	OutUIDataList.Reserve(ProfessionLevelUIDataList.Num());
	for (UObject* UIData : ProfessionLevelUIDataList)
	{
		OutUIDataList.Add(UIData);
	}
	return OutUIDataList;
}

TArray<UObject*> ULxProfessionWidget::GetReversedProfessionLevelListUIData() const
{
	TArray<UObject*> OutUIDataList;
	OutUIDataList.Reserve(ProfessionLevelUIDataList.Num());
	for (int32 LevelIndex = ProfessionLevelUIDataList.Num() - 1; LevelIndex >= 0; --LevelIndex)
	{
		OutUIDataList.Add(ProfessionLevelUIDataList[LevelIndex]);
	}
	return OutUIDataList;
}

void ULxProfessionWidget::GetSelectedProfessionRequirementDisplayText(FText& OutRequirementDisplayText, bool& bOutHasRequirementDisplayText) const
{
	if (SelectedProfessionDetailUIData != nullptr)
	{
		SelectedProfessionDetailUIData->GetRequirementDisplayText(OutRequirementDisplayText, bOutHasRequirementDisplayText);
		return;
	}

	OutRequirementDisplayText = FText::GetEmpty();
	bOutHasRequirementDisplayText = false;
}

void ULxProfessionWidget::GetSelectedProfessionInfluenceDisplayText(FText& OutInfluenceDisplayText, bool& bOutHasInfluenceDisplayText) const
{
	if (SelectedProfessionDetailUIData != nullptr)
	{
		SelectedProfessionDetailUIData->GetInfluenceDisplayText(OutInfluenceDisplayText, bOutHasInfluenceDisplayText);
		return;
	}

	OutInfluenceDisplayText = FText::GetEmpty();
	bOutHasInfluenceDisplayText = false;
}

void ULxProfessionWidget::BindDataTransferComponent(ULxCharacterDataTransferComponent* InDataTransferComponent)
{
	UnbindDataTransferComponent();
	m_pCharacterDataTransferComponent = InDataTransferComponent;

	if (m_pCharacterDataTransferComponent != nullptr)
	{
		m_pCharacterDataTransferComponent->OnProfessionChanged.RemoveAll(this);
		m_pCharacterDataTransferComponent->OnProfessionChanged.AddUObject(this, &ULxProfessionWidget::HandleProfessionChanged);
	}
}

void ULxProfessionWidget::UnbindDataTransferComponent()
{
	if (m_pCharacterDataTransferComponent != nullptr)
	{
		m_pCharacterDataTransferComponent->OnProfessionChanged.RemoveAll(this);
	}

	m_pCharacterDataTransferComponent = nullptr;
}

ULxProfessionListItemUIData* ULxProfessionWidget::BuildProfessionListItemUIData(ULxProfessionDefinition* ProfessionDefinition)
{
	if (ProfessionDefinition == nullptr || m_pCharacterDataTransferComponent == nullptr)
	{
		return nullptr;
	}

	const FGameplayTag ProfessionIDTag = ProfessionDefinition->GetProfessionIDTag();
	FLxProfessionRuntimeData RuntimeData;
	if (!m_pCharacterDataTransferComponent->GetProfessionRuntimeData(ProfessionIDTag, RuntimeData))
	{
		return nullptr;
	}

	ULxProfessionListItemUIData* UIData = NewObject<ULxProfessionListItemUIData>(this);
	if (UIData == nullptr)
	{
		return nullptr;
	}

	const FLxProfessionBaseInfo BaseInfo = ProfessionDefinition->GetProfessionBaseInfo();
	UIData->ProfessionDefinition = ProfessionDefinition;
	UIData->ProfessionIDTag = ProfessionIDTag;
	UIData->ProfessionType = ProfessionDefinition->GetProfessionType();
	UIData->ProfessionIcon = BaseInfo.ProfessionIcon;
	UIData->ProfessionIconTexture = BaseInfo.ProfessionIcon.LoadSynchronous();
	UIData->ProfessionName = ProfessionDefinition->GetProfessionDisplayName();
	UIData->ProfessionDescription = BaseInfo.ProfessionDescription;
	UIData->CurrentLevel = RuntimeData.Level;
	UIData->MaxLevel = ProfessionDefinition->GetMaxLevel();
	UIData->CurrentExperience = RuntimeData.Experience;
	UIData->bLearned = true;
	UIData->bSelected = ProfessionIDTag == SelectedProfessionIDTag;
	UIData->OnSelectProfessionRequested.RemoveAll(this);
	UIData->OnSelectProfessionRequested.AddUObject(this, &ULxProfessionWidget::HandleProfessionListItemSelectRequested);
	return UIData;
}

ULxProfessionLevelNodeUIData* ULxProfessionWidget::BuildProfessionLevelNodeUIData(ULxProfessionDefinition* ProfessionDefinition, const FLxProfessionRuntimeData& ProfessionRuntimeData, int32 Level)
{
	if (ProfessionDefinition == nullptr || Level <= 0)
	{
		return nullptr;
	}

	FLxProfessionLevelEffectConfig LevelEffectConfig;
	if (!ProfessionDefinition->GetLevelEffectConfig(Level, LevelEffectConfig))
	{
		return nullptr;
	}

	ULxProfessionLevelNodeUIData* UIData = NewObject<ULxProfessionLevelNodeUIData>(this);
	if (UIData == nullptr)
	{
		return nullptr;
	}

	const int32 CurrentLevel = ProfessionRuntimeData.ProfessionIDTag.IsValid() ? ProfessionRuntimeData.Level : 0;
	const bool bCurrentLevel = CurrentLevel == Level;
	const bool bUnlocked = CurrentLevel >= Level;
	const float RequiredExperience = LevelEffectConfig.RequiredExperience;
	float ExperienceProgress = 0.f;
	if (bUnlocked && !bCurrentLevel)
	{
		ExperienceProgress = 1.f;
	}
	else if (bCurrentLevel)
	{
		ExperienceProgress = RequiredExperience > KINDA_SMALL_NUMBER
			? FMath::Clamp(ProfessionRuntimeData.Experience / RequiredExperience, 0.f, 1.f)
			: 1.f;
	}

	UIData->ProfessionIDTag = ProfessionDefinition->GetProfessionIDTag();
	UIData->Level = Level;
	UIData->bUnlocked = bUnlocked;
	UIData->bCurrentLevel = bCurrentLevel;
	UIData->bLocked = !bUnlocked;
	UIData->CurrentExperience = bCurrentLevel ? ProfessionRuntimeData.Experience : (bUnlocked ? RequiredExperience : 0.f);
	UIData->RequiredExperience = RequiredExperience;
	UIData->ExperienceProgress = ExperienceProgress;
	UIData->LevelEffectConfig = LevelEffectConfig;
	UIData->EffectTextList = BuildLevelEffectTextList(LevelEffectConfig, UIData->EffectIconList);
	return UIData;
}

ULxProfessionDetailUIData* ULxProfessionWidget::BuildSelectedProfessionDetailUIData()
{
	if (SelectedProfessionUIData == nullptr)
	{
		return nullptr;
	}

	ULxProfessionDetailUIData* DetailUIData = NewObject<ULxProfessionDetailUIData>(this);
	if (DetailUIData == nullptr)
	{
		return nullptr;
	}

	DetailUIData->ProfessionListItemData = SelectedProfessionUIData;
	DetailUIData->ProfessionDefinition = SelectedProfessionUIData->ProfessionDefinition;
	DetailUIData->ProfessionIDTag = SelectedProfessionUIData->ProfessionIDTag;
	DetailUIData->ProfessionType = SelectedProfessionUIData->ProfessionType;
	DetailUIData->ProfessionIcon = SelectedProfessionUIData->ProfessionIcon;
	DetailUIData->ProfessionIconTexture = SelectedProfessionUIData->ProfessionIconTexture;
	DetailUIData->ProfessionName = SelectedProfessionUIData->ProfessionName;
	DetailUIData->ProfessionDescription = SelectedProfessionUIData->ProfessionDescription;
	DetailUIData->CurrentLevel = SelectedProfessionUIData->CurrentLevel;
	DetailUIData->MaxLevel = SelectedProfessionUIData->MaxLevel;
	DetailUIData->CurrentExperience = SelectedProfessionUIData->CurrentExperience;
	DetailUIData->bLearned = SelectedProfessionUIData->bLearned;

	for (UObject* LevelUIData : ProfessionLevelUIDataList)
	{
		if (ULxProfessionLevelNodeUIData* LevelNodeUIData = Cast<ULxProfessionLevelNodeUIData>(LevelUIData))
		{
			DetailUIData->LevelNodeUIDataList.Add(LevelNodeUIData);
		}
	}

	if (ULxProfessionDefinition* ProfessionDefinition = SelectedProfessionUIData->ProfessionDefinition)
	{
		DetailUIData->DependencyRules = ProfessionDefinition->GetDependencyRules();
		DetailUIData->AttributeRequirements = ProfessionDefinition->GetAttributeRequirements();
		DetailUIData->StateRequirements = ProfessionDefinition->GetStateRequirements();
		DetailUIData->InfluenceRules = ProfessionDefinition->GetInfluenceRules();

		const FLxProfessionRichDisplayTextResult RequirementDisplayTextResult = LxProfessionDisplayTools::BuildRequirementDisplayText(ProfessionDefinition, m_pCharacterDataTransferComponent);
		DetailUIData->RequirementDisplayText = RequirementDisplayTextResult.DisplayText;
		DetailUIData->bHasRequirementDisplayText = RequirementDisplayTextResult.bHasDisplayText;

		const FLxProfessionRichDisplayTextResult InfluenceDisplayTextResult = LxProfessionDisplayTools::BuildInfluenceDisplayText(ProfessionDefinition, m_pCharacterDataTransferComponent);
		DetailUIData->InfluenceDisplayText = InfluenceDisplayTextResult.DisplayText;
		DetailUIData->bHasInfluenceDisplayText = InfluenceDisplayTextResult.bHasDisplayText;
	}

	return DetailUIData;
}

ULxProfessionListItemUIData* ULxProfessionWidget::GetSafeSelectedProfessionUIData()
{
	if (SelectedProfessionUIData != nullptr)
	{
		return SelectedProfessionUIData;
	}

	if (EmptySelectedProfessionUIData == nullptr)
	{
		EmptySelectedProfessionUIData = NewObject<ULxProfessionListItemUIData>(this);
	}
	return EmptySelectedProfessionUIData;
}

ULxProfessionDetailUIData* ULxProfessionWidget::GetSafeSelectedProfessionDetailUIData(ULxProfessionListItemUIData* InSafeListItemData)
{
	if (SelectedProfessionDetailUIData != nullptr)
	{
		return SelectedProfessionDetailUIData;
	}

	if (EmptySelectedProfessionDetailUIData == nullptr)
	{
		EmptySelectedProfessionDetailUIData = NewObject<ULxProfessionDetailUIData>(this);
	}

	if (EmptySelectedProfessionDetailUIData != nullptr)
	{
		EmptySelectedProfessionDetailUIData->ProfessionListItemData = InSafeListItemData;
	}
	return EmptySelectedProfessionDetailUIData;
}

TArray<FText> ULxProfessionWidget::BuildLevelEffectTextList(const FLxProfessionLevelEffectConfig& LevelEffectConfig, TArray<FSlateBrush>& OutIcons)
{
	TArray<FText> EffectTextList;
	OutIcons.Reset();
	FLxTypedAttributeSnapshot Snapshot;
	if (m_pCharacterDataTransferComponent) m_pCharacterDataTransferComponent->GetAllCharacterAttributes(Snapshot);
	for (const FLxEntryQuote& EntryQuote : LevelEffectConfig.LevelEntryQuotes)
	{
		if (ULxEntryObjectBase* EntryObject = ULxEntryObjectBase::CreateEnterObject(this, EntryQuote))
		{
			EffectTextList.Add(EntryObject->GetDisplayName());
			FSlateBrush Icon; Icon.DrawAs = ESlateBrushDrawType::NoDrawType;
			FLxAttributeDisplayData Attribute;
			if (const auto* Gain = Cast<ULxEntryObjectAttributeGain>(EntryObject);
				Gain && FLxAttributeValueTool::FindDisplayDataByIDTag(Snapshot, Gain->GetAttributeGainData().AttributeIDTag, Attribute))
				Icon = Attribute.ShowInfo.IconConfig.MakeBrush();
			OutIcons.Add(Icon);
		}
	}

	return EffectTextList;
}

void ULxProfessionWidget::NotifyProfessionListUpdated()
{
	const TArray<UObject*> UIDataList = GetProfessionListUIData();
	OnProfessionListUIDataUpdated.Broadcast(UIDataList);
	OnProfessionListUpdated(UIDataList);
	if (auto* List = Cast<UListView>(GetWidgetFromName(TEXT("职业列表"))))
	{
		List->SetListItems(UIDataList);
		if (SelectedProfessionUIData) List->SetSelectedItem(SelectedProfessionUIData);
	}
}

void ULxProfessionWidget::NotifyProfessionLevelListUpdated()
{
	const TArray<UObject*> UIDataList = GetProfessionLevelListUIData();
	OnProfessionLevelUIDataUpdated.Broadcast(UIDataList);
	OnProfessionLevelListUpdated(UIDataList);
	RefreshExpandedLevelList();
}

void ULxProfessionWidget::RefreshExpandedLevelList()
{
	auto* Rows = Cast<UVerticalBox>(GetWidgetFromName(TEXT("职业等级条目列表")));
	if (!Rows) return;
	Rows->ClearChildren();
	if (!LevelNodeWidgetClass) return;
	for (int32 Index = 0; Index < ProfessionLevelUIDataList.Num(); ++Index)
	{
		auto* Row = CreateWidget<ULxProfessionLevelNodeWidget>(this, LevelNodeWidgetClass);
		if (!Row) continue;
		Row->SetProfessionLevelNodeData(Cast<ULxProfessionLevelNodeUIData>(ProfessionLevelUIDataList[Index]), Index == ProfessionLevelUIDataList.Num() - 1);
		Rows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, 1.f));
	}
}

void ULxProfessionWidget::NotifySelectedProfessionUpdated()
{
	SelectedProfessionDetailUIData = BuildSelectedProfessionDetailUIData();
	ULxProfessionListItemUIData* SafeSelectedProfessionUIData = GetSafeSelectedProfessionUIData();
	ULxProfessionDetailUIData* SafeSelectedProfessionDetailUIData = GetSafeSelectedProfessionDetailUIData(SafeSelectedProfessionUIData);
	OnSelectedProfessionUpdated(SafeSelectedProfessionUIData);
	OnSelectedProfessionDetailUIDataUpdated.Broadcast(SafeSelectedProfessionDetailUIData);
	OnSelectedProfessionDetailUpdated(SafeSelectedProfessionDetailUIData);
	RefreshProfessionPresentation();
}

void ULxProfessionWidget::HandleProfessionChanged()
{
	RefreshProfessionList();
}

void ULxProfessionWidget::HandleProfessionListItemSelectRequested(ULxProfessionListItemUIData* InProfessionListItemData)
{
	SelectProfessionByListItemData(InProfessionListItemData);
}
