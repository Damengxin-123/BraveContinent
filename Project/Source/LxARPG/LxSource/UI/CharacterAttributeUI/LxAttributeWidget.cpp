#include "LxAttributeWidget.h"

#include "Algo/Sort.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "LxAttributeRowWidget.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"
#include "LxARPG/LxSource/Core/Tools/LxAttributeValueTool.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/UI/UICore/LxUITextData.h"

void ULxAttributeWidget::UpdateUIComponents(ULxCharacterDataTransferComponent* CharacterDataTransferComponent)
{
	BindDataTransferComponent(CharacterDataTransferComponent);
	Super::UpdateUIComponents(CharacterDataTransferComponent);
	RefreshCharacterPresentation();
}

void ULxAttributeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (!IsDesignTime())
	{
		BindDataTransferComponent(m_pCharacterDataTransferComponent);
		RefreshCharacterPresentation();
	}
}

void ULxAttributeWidget::RefreshCharacterPresentation()
{
	RefreshCharacterIdentity();
	RefreshAttributeListFromDataTransfer();
}

void ULxAttributeWidget::NativeDestruct()
{
	UnbindDataTransferComponent();
	Super::NativeDestruct();
}

void ULxAttributeWidget::HandleCharacterAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot)
{
	LxAttributePresentation::Build(AttributeSnapshot, AbilityRows, AttributeGroups);
	RefreshGroupedWidgets();
	OnAttributeGroupsUpdated(AbilityRows, AttributeGroups);
	OnAttributeListUpdated(BuildAttributesUIDataList(AttributeSnapshot));
}

FText ULxAttributeWidget::GetAttributeValueStringByIDTag(FGameplayTag InAttributeIDTag) const
{
	if (!m_pCharacterDataTransferComponent)
	{
		return FText::GetEmpty();
	}

	FLxAttributeDisplayData AttributeData;
	if (!GetAttributeDisplayDataByIDTag(InAttributeIDTag, AttributeData))
	{
		return FText::GetEmpty();
	}
	return AttributeData.DisplayText;
}

bool ULxAttributeWidget::GetAttributeDisplayDataByIDTag(const FGameplayTag InAttributeIDTag, FLxAttributeDisplayData& OutAttributeData) const
{
	if (!m_pCharacterDataTransferComponent)
	{
		return false;
	}

	FLxTypedAttributeSnapshot AttributeSnapshot;
	m_pCharacterDataTransferComponent->GetAllCharacterAttributes(AttributeSnapshot);
	return FLxAttributeValueTool::FindDisplayDataByIDTag(AttributeSnapshot, InAttributeIDTag, OutAttributeData);
}

void ULxAttributeWidget::BindDataTransferComponent(ULxCharacterDataTransferComponent* InDataTransferComponent)
{
	UnbindDataTransferComponent();
	m_pCharacterDataTransferComponent = InDataTransferComponent;
	BoundDataTransfer = InDataTransferComponent;

	if (m_pCharacterDataTransferComponent == nullptr)
	{
		return;
	}

	m_pCharacterDataTransferComponent->OnCharacterAttributeChanged.RemoveDynamic(this, &ULxAttributeWidget::HandleCharacterAttributesChanged);
	m_pCharacterDataTransferComponent->OnCharacterAttributeChanged.AddDynamic(this, &ULxAttributeWidget::HandleCharacterAttributesChanged);
}

void ULxAttributeWidget::UnbindDataTransferComponent()
{
	if (ULxCharacterDataTransferComponent* Previous = BoundDataTransfer.Get())
		Previous->OnCharacterAttributeChanged.RemoveDynamic(this, &ULxAttributeWidget::HandleCharacterAttributesChanged);
	BoundDataTransfer.Reset();
}

void ULxAttributeWidget::RefreshAttributeListFromDataTransfer()
{
	if (m_pCharacterDataTransferComponent == nullptr)
	{
		HandleCharacterAttributesChanged(FLxTypedAttributeSnapshot());
		return;
	}

	FLxTypedAttributeSnapshot AttributeSnapshot;
	m_pCharacterDataTransferComponent->GetAllCharacterAttributes(AttributeSnapshot);
	HandleCharacterAttributesChanged(AttributeSnapshot);
}

TArray<ULxUITextData*> ULxAttributeWidget::BuildAttributesUIDataList(const FLxTypedAttributeSnapshot& AttributeSnapshot)
{
	TArray<ULxUITextData*> UIDataList;
	TArray<FLxAttributeDisplayData> DisplayDataList;
	FLxAttributeValueTool::BuildDisplayDataList(AttributeSnapshot, DisplayDataList);
	DisplayDataList.RemoveAll([](const FLxAttributeDisplayData& AttributeData)
	{
		return !AttributeData.ShowInfo.IsVisible || AttributeData.AttributeIDTag.MatchesTag(
			FGameplayTag::RequestGameplayTag(TEXT("属性.能力值"), false));
	});

	Algo::Sort(DisplayDataList, [](const FLxAttributeDisplayData& Left, const FLxAttributeDisplayData& Right)
	{
		return Left.AttributeIDTag.ToString() < Right.AttributeIDTag.ToString();
	});

	UIDataList.Reserve(DisplayDataList.Num());
	bool IsDarkColor = true;
	for (const FLxAttributeDisplayData& AttributeData : DisplayDataList)
	{
		ULxUITextData* AttributeUIData = NewObject<ULxUITextData>(this);
		if (!AttributeUIData)
		{
			continue;
		}

		AttributeUIData->DisplayText = AttributeData.DisplayText;
		AttributeUIData->IsDarkColor = IsDarkColor;
		UIDataList.Add(AttributeUIData);
		IsDarkColor = !IsDarkColor;
	}

	return UIDataList;
}

void ULxAttributeWidget::RefreshGroupedWidgets()
{
	if (!WidgetTree) return;
	TMap<FGameplayTag, ULxAttributeRowWidget*> Widgets;
	WidgetTree->ForEachWidget([&Widgets](UWidget* Widget)
	{
		if (ULxAttributeRowWidget* Row = Cast<ULxAttributeRowWidget>(Widget))
		{
			Widgets.Add(Row->AttributeTag, Row);
			Row->SetVisibility(ESlateVisibility::Collapsed);
		}
	});
	for (const FLxAttributeUIRow& Data : AbilityRows)
	{
		if (ULxAttributeRowWidget* const* Row = Widgets.Find(Data.AttributeTag))
		{
			(*Row)->SetAttributeData(Data);
			(*Row)->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}
	for (const FLxAttributeUIGroup& Group : AttributeGroups)
	{
		const FString Category = Group.CategoryTag.ToString().RightChop(3);
		UVerticalBox* Panel = Cast<UVerticalBox>(GetWidgetFromName(FName(*(Category + TEXT("属性列表")))));
		if (UWidget* Section = GetWidgetFromName(FName(*(Category + TEXT("属性分组")))))
			Section->SetVisibility(Group.Rows.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		for (const FLxAttributeUIRow& Data : Group.Rows)
		{
			ULxAttributeRowWidget* Row = Widgets.FindRef(Data.AttributeTag);
			if (!Row && Panel && AttributeRowClass)
			{
				Row = CreateWidget<ULxAttributeRowWidget>(this, AttributeRowClass);
				if (Row) Panel->AddChildToVerticalBox(Row);
			}
			if (Row)
			{
				Row->SetAttributeData(Data);
				Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			}
		}
	}
}

void ULxAttributeWidget::RefreshCharacterIdentity()
{
	const ALxBaseCharacter* Character = m_pCharacterDataTransferComponent
		? Cast<ALxBaseCharacter>(m_pCharacterDataTransferComponent->GetOwner()) : nullptr;
	FText Race = NSLOCTEXT("LxAttributeUI", "UnknownRace", "未知种族");
	if (Character)
	{
		switch (Character->GetCharacterRace())
		{
		case ELxCharacterRaceType::Human: Race = NSLOCTEXT("LxAttributeUI", "Human", "人类"); break;
		case ELxCharacterRaceType::Elves: Race = NSLOCTEXT("LxAttributeUI", "Elves", "精灵"); break;
		case ELxCharacterRaceType::Dwarves: Race = NSLOCTEXT("LxAttributeUI", "Dwarves", "矮人"); break;
		case ELxCharacterRaceType::Dragon: Race = NSLOCTEXT("LxAttributeUI", "Dragon", "龙族"); break;
		case ELxCharacterRaceType::Beastmen_1:
		case ELxCharacterRaceType::Beastmen_2: Race = NSLOCTEXT("LxAttributeUI", "Beastmen", "兽人"); break;
		default: break;
		}
		if (const ALxPlayerCharacter* Player = Cast<ALxPlayerCharacter>(Character))
		{
			FLxCharacterRaceConfig Config; FString Error;
			const ULxGameDataTablesManager* Manager = LxCharacterRace::GetConfiguredManager();
			if (Manager && Player->GetCharacterConfigID().IsValid()
				&& Manager->GetCharacterRaceConfig(Player->GetCharacterConfigID(), Config, Error)
				&& Config.Race == Character->GetCharacterRace() && !Config.RaceName.IsEmpty()) Race = Config.RaceName;
		}
		FText Gender;
		if (Character->GetCharacterGender() == ELxCharacterGender::Female) Gender = NSLOCTEXT("LxAttributeUI", "Female", "女性");
		if (Character->GetCharacterGender() == ELxCharacterGender::Male) Gender = NSLOCTEXT("LxAttributeUI", "Male", "男性");
		IdentityText = Gender.IsEmpty() ? Race : FText::Format(NSLOCTEXT("LxAttributeUI", "Identity", "{0} · {1}"), Race, Gender);
	}
	else IdentityText = NSLOCTEXT("LxAttributeUI", "NoCharacter", "未绑定角色");
	if (CharacterIdentityText) CharacterIdentityText->SetText(IdentityText);
	if (CharacterPortraitImage)
	{
		UTexture2D* Portrait = Character ? Character->GetCharacterPortrait() : nullptr;
		CharacterPortraitImage->SetBrushFromTexture(Portrait);
		CharacterPortraitImage->SetVisibility(Portrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	OnCharacterIdentityUpdated(IdentityText);
}
