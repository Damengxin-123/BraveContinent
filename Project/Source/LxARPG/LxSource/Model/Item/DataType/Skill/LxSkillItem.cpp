#include "LxSkillItem.h"

#include "Engine/Texture2D.h"
#include "NativeGameplayTags.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillCastComponent.h"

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
	if (!ItemIsValid())
	{
		return ELxItemUseState::Failed;
	}

	if (!SkillObject)
	{
		CreateSkillObject();
	}

	if (!SkillObject)
	{
		return ELxItemUseState::Failed;
	}

	if (!SkillObject->TryReleaseSkillDirectly())
	{
		return ELxItemUseState::Failed;
	}

	return ELxItemUseState::CastSkill;
}

ELxItemUseState ULxSkillItem::ItemUseStart()
{
	if (!ItemIsValid())
	{
		return ELxItemUseState::Failed;
	}

	if (!SkillObject)
	{
		CreateSkillObject();
	}

	if (!SkillObject)
	{
		return ELxItemUseState::Failed;
	}

	if (SkillObject->CanSkillCharge())
	{
		if (!SkillObject->TryStartSkillCharge())
		{
			return ELxItemUseState::Failed;
		}

		return ELxItemUseState::CastSkill;
	}

	if (!SkillObject->TryReleaseSkillDirectly())
	{
		return ELxItemUseState::Failed;
	}

	return ELxItemUseState::CastSkill;
}

ELxItemUseState ULxSkillItem::ItemUseEnd()
{
	if (!ItemIsValid() || !SkillObject)
	{
		return ELxItemUseState::Failed;
	}

	if (!SkillObject->CanSkillCharge())
	{
		ULxSkillCastModule* Module = SkillObject->ResolveSkillCastModule();
		return SkillObject->IsSustainedReleaseSkill() && Module
			&& Module->EndUseSkillItem(this, SkillObject->GetSkillCastContext())
			? ELxItemUseState::CastSkill : ELxItemUseState::Failed;
	}

	if (!SkillObject->TryEndSkillCharge())
	{
		return ELxItemUseState::Failed;
	}

	return ELxItemUseState::CastSkill;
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
