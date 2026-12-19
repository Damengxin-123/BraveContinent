#include "LxSkillItem.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "GameFramework/Actor.h"

#include "Engine/Texture2D.h"
#include "NativeGameplayTags.h"

/** 自制技能通用分类标签，用于动画和过滤；具体身份由实例 GUID 决定。 */
UE_DEFINE_GAMEPLAY_TAG_STATIC(LxRuneSkillItemTag, TEXT("物品.技能.自制"));

void ULxSkillItem::SetRuneSkill(FGuid Id, const FText& Name, const FText& Description,
	UTexture2D* Icon, ULxSkillFlowAsset* Flow)
{
	FLxSkillItemInformation Info;
	Info.ItemIDTag = LxRuneSkillItemTag;
	Info.ItemRarity = ELxItemRarityType::Ordinary;
	Info.ItemDisplayName = Name;
	Info.ItemDisplayDescription = Description;
	Info.ItemIcon = Icon;
	Info.SkillFlow = Flow;
	RuneSkillId = Id;
	SetItemData(&Info, 1);
}

FLxSkillItemInformation::FLxSkillItemInformation()
{
	ItemType = ELxItemType::Skill;
	ItemIDTag = LxTag_Item_Skill;
	ItemCount = 1;
	ItemCountMax = 1;
}

ULxSkillItem::ULxSkillItem()
{
	SkillItemInformation = FLxSkillItemInformation();
}

ULxSkillItem::~ULxSkillItem()
{
}

ELxItemUseState ULxSkillItem::ItemUse()
{
	auto* Owner = GetTypedOuter<AActor>();
	auto* Data = Owner ? Owner->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	return Data && ItemIsValid() && Data->SubmitSkillInput(ItemIDTag(), ELxSkillReleaseInputState::Start, {}, GetRuneSkillId())
		? ELxItemUseState::CastSkill : ELxItemUseState::Failed;
}

ELxItemUseState ULxSkillItem::ItemUseStart()
{
	auto* Owner = GetTypedOuter<AActor>();
	auto* Data = Owner ? Owner->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	return Data && ItemIsValid() && Data->SubmitSkillInput(ItemIDTag(), ELxSkillReleaseInputState::Start, {}, GetRuneSkillId())
		? ELxItemUseState::CastSkill : ELxItemUseState::Failed;
}

ELxItemUseState ULxSkillItem::ItemUseEnd()
{
	auto* Owner = GetTypedOuter<AActor>();
	auto* Data = Owner ? Owner->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	return Data && ItemIsValid() && Data->SubmitSkillInput(ItemIDTag(), ELxSkillReleaseInputState::End, {}, GetRuneSkillId())
		? ELxItemUseState::CastSkill : ELxItemUseState::Failed;
}

void ULxSkillItem::InvalidateSkillItem()
{
	SkillItemInformation.ItemCount = 0;
	BroadcastItemCountChanged();
}

FLxString ULxSkillItem::ItemCountText()
{
	return SkillItemInformation.ItemCount > 1 ? FLxString(SkillItemInformation.ItemCount) : FLxString();
}

ULxSkill* ULxSkillItem::GetOrCreateSkillObject()
{
	if (!SkillObject)
	{
		CreateSkillObject();
	}

	return SkillObject;
}

void ULxSkillItem::SetItemData(const FLxItemInformationBase* InItemData, FLxItemCount InItemCount)
{
	if (!InItemData || InItemData->ItemType != ELxItemType::Skill)
	{
		return;
	}

	SkillItemInformation = *static_cast<const FLxSkillItemInformation*>(InItemData);
	SkillItemInformation.ItemCount = InItemCount;
	SkillObject = nullptr;
}

FLxItemInformationBase* ULxSkillItem::ItemBase()
{
	return &SkillItemInformation;
}

void ULxSkillItem::CreateSkillObject()
{
	SkillObject = nullptr;
	if (SkillItemInformation.SkillFlow)
	{
		SkillObject = NewObject<ULxSkill>(this);
		SkillObject->FlowAsset = SkillItemInformation.SkillFlow;
		return;
	}
}
