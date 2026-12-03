#include "LxQuestRewardEntryWidget.h"

#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxRarityInfoData.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemGridWidget.h"

namespace LxQuestRewardPresentation
{
	/** 缺少物品静态配置时保留可读的标签末段，避免显示完整内部标签或空名称。 */
	FText FallbackName(const FGameplayTag& ItemIDTag)
	{
		const FString Tag = ItemIDTag.ToString();
		int32 LastSeparator = INDEX_NONE;
		Tag.FindLastChar(TEXT('.'), LastSeparator);
		const FString Name = Tag.Mid(LastSeparator + 1);
		return Name.IsEmpty() ? NSLOCTEXT("LxQuestUI", "UnknownRewardItem", "物品信息暂不可用") : FText::FromString(Name);
	}
}

void ULxQuestRewardViewData::SetRewardData(FGameplayTag InItemIDTag, int32 InItemCount)
{
	ItemIDTag = InItemIDTag;
	ItemCount = FMath::Max(0, InItemCount);
	ItemDisplayName = LxQuestRewardPresentation::FallbackName(ItemIDTag);
	ItemIcon = nullptr;
	ItemRarity = ELxItemRarityType::None;
	RarityColor = FLinearColor::FromSRGBColor(FColor(0xA6, 0x9B, 0x86));
	bHasItemDefinition = false;
	if (!ItemIDTag.IsValid()) return;

	// 静态查询只复制展示参数，不创建 ULxItemBase，因此不会生成实例身份或触发奖励逻辑。
	if (const FLxItemInformationBase* Information = LxItemConfig::GetItemData(ItemIDTag))
	{
		bHasItemDefinition = true;
		if (!Information->ItemDisplayName.IsEmpty()) ItemDisplayName = Information->ItemDisplayName;
		ItemIcon = Information->ItemIcon.LoadSynchronous();
		ItemRarity = Information->ItemRarity;
		UDataTable* RarityTable = LoadObject<UDataTable>(nullptr,
			TEXT("/Game/项目内容/功能资产/数据表格/可视化表格/稀有度显示信息表.稀有度显示信息表"));
		if (RarityTable && RarityTable->GetRowStruct() == FLxRarityInfo::StaticStruct())
		{
			// 按行内枚举匹配，兼容数字或中文命名的实际表行，不依赖编辑器行名约定。
			TArray<FLxRarityInfo*> Rarities;
			RarityTable->GetAllRows<FLxRarityInfo>(TEXT("任务奖励稀有度"), Rarities);
			for (const FLxRarityInfo* Rarity : Rarities)
				if (Rarity && Rarity->RarityType == ItemRarity)
				{
					RarityColor = Rarity->RarityColor;
					break;
				}
		}
	}
}

void ULxQuestRewardEntryWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	RewardData = Cast<ULxQuestRewardViewData>(ListItemObject);
	IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
	RefreshRewardPresentation();
	OnRewardDataUpdated(RewardData);
}

void ULxQuestRewardEntryWidget::NativeOnEntryReleased()
{
	RewardData = nullptr;
	RefreshRewardPresentation();
	OnRewardDataUpdated(nullptr);
	IUserObjectListEntry::NativeOnEntryReleased();
}

void ULxQuestRewardEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshRewardPresentation();
}

void ULxQuestRewardEntryWidget::RefreshRewardPresentation()
{
	const ULxQuestRewardViewData* Data = RewardData.Get();
	if (auto* Grid = Cast<ULxItemGridWidget>(GetWidgetFromName(TEXT("奖励物品格子"))))
	{
		// 与背包复用同一个格子蓝图，仅解析静态展示数据；不创建物品、槽位或可领取对象。
		if (Data && Data->ItemIDTag.IsValid() && Data->ItemCount > 0)
			Grid->SetStaticItemPreview(Data->ItemIDTag, Data->ItemCount, false);
		else
			Grid->ClearStaticItemPreview();
	}
	// 兼容旧蓝图控件引用，但奖励格子外不再直接显示名称、数量或第二套品质样式。
	for (const TCHAR* LegacyName : {TEXT("奖励名称"), TEXT("奖励数量"), TEXT("奖励图标"), TEXT("奖励缺失图标"), TEXT("奖励品质线")})
	{
		if (auto* Widget = GetWidgetFromName(LegacyName)) Widget->SetVisibility(ESlateVisibility::Collapsed);
	}
}
