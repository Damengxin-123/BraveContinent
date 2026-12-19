#include "LxItemGridWidget.h"
#include "LxARPG/LxSource/Core/Tools/LxString.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/UI/TreasureChest/LxTreasureChestWidget.h"
#include "Rendering/DrawElements.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemOperationUIRouter.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Border.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTradeContainerInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxWarehouseInteractionComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemDragInfo.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemDragIconWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/UI/Trade/LxTradeContainerWidget.h"
#include "LxARPG/LxSource/UI/Warehouse/LxWarehouseWidget.h"

namespace
{
	bool IsShortcutInputActionID(ELxInputActionID InInputActionID)
	{
		return InInputActionID >= ELxInputActionID::Shortcut0
			&& InInputActionID <= ELxInputActionID::Shortcut9;
	}

	/** 为技能释放构建上下文；玩家角色优先使用准星瞄准结果，其他角色保持原有通用上下文。 */
	FLxSkillCastContext MakeSkillCastContextForWidget(const ULxItemGridWidget* Widget,
		ULxCharacterDataTransactionComponent* SkillCastComponent, UObject* SourceObject)
	{
		if (const ALxPlayerCharacter* PlayerCharacter = Widget
			? Cast<ALxPlayerCharacter>(Widget->GetOwningPlayerPawn())
			: nullptr)
		{
			if (ULxCharacterDataTransactionComponent* PlayerAimComponent = PlayerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>())
			{
				return PlayerAimComponent->MakeAimSkillCastContext(SourceObject);
			}
		}

		return SkillCastComponent->MakeSkillCastContext(SourceObject);
	}
}

void ULxItemGridWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 蓝图构造完成后统一刷新，避免初始空槽位错过默认图标设置。
	BroadcastGridDataChanged();
}

int32 ULxItemGridWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Clip, Elements, Layer, Style, bEnabled);
	if (!bCurrentChestSearch) return Layer;
	const auto* Chest = Cast<ULxTreasureChestWidget>(ItemOwnerWindow.Get());
	const float Progress = Chest ? Chest->GetCurrentSearchProgress() : -1.f;
	if (Progress < 0.f) return Layer;
	const FVector2f Center = FVector2f(Geometry.GetLocalSize()) * .5f;
	const float Radius = FMath::Min(Center.X, Center.Y) * .42f;
	// 从十二点方向起笔，按实际搜索进度绘制金色圆弧。
	const auto DrawArc = [&](float Fraction, FLinearColor Color)
	{
		const int32 Segments = FMath::Max(1, FMath::CeilToInt(48.f * Fraction));
		TArray<FVector2f> Points;
		Points.Reserve(Segments + 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Angle = 2.f * PI * Fraction * Index / Segments - HALF_PI;
			Points.Add(Center + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
		}
		FSlateDrawElement::MakeLines(Elements, ++Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None,
			Color * Style.GetColorAndOpacityTint(), true, 3.f);
	};
	DrawArc(1.f, FLinearColor(.28f,.22f,.14f,.28f));
	if (Progress > 0.f) DrawArc(Progress, FLinearColor(.85f,.48f,.10f,1.f));
	return Layer;
}

void ULxItemGridWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	InitItemData(ListItemObject);
}

void ULxItemGridWidget::NativeOnItemSelectionChanged(bool bIsSelected)
{
	IUserObjectListEntry::NativeOnItemSelectionChanged(bIsSelected);
	if (ItemSelectionBorder) ItemSelectionBorder->SetVisibility(bIsSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void ULxItemGridWidget::NativeOnEntryReleased()
{
	FinishRightMouseUse(false);
	ItemOwnerWindow.Reset();
	bAwaitingChestSearch = false;
	if (bCurrentChestSearch) ForceVolatile(false);
	bCurrentChestSearch = false;
	SetCurrentSlotDataInternal(nullptr);
	IUserObjectListEntry::NativeOnEntryReleased();
	if (ItemSelectionBorder) ItemSelectionBorder->SetVisibility(ESlateVisibility::Collapsed);
}

void ULxItemGridWidget::NativeDestruct()
{
	FinishRightMouseUse(false);
	if (CurrentSlotData) CurrentSlotData->OnItemDataChanged.RemoveAll(this);
	CurrentSlotData = nullptr;
	ItemOwnerWindow.Reset();
	ResetStaticItemPreview();
	Super::NativeDestruct();
}

void ULxItemGridWidget::HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue)
{
	if (bStaticItemPreview) return;
	if (!IsShortcutInputActionID(InInputActionID) || GetSlotType() != ELxItemSlotType::Shortcut)
	{
		return;
	}

	if (InValue.m_blValue)
	{
		StartUseItem();
	}
	else
	{
		EndUseItem();
	}
}

ELxItemSlotType ULxItemGridWidget::GetSlotType() const
{
	if (CurrentSlotData)
	{
		return CurrentSlotData->GetSlotType();
	}
	return ELxItemSlotType::None;
}

ELxItemType ULxItemGridWidget::GetItemType() const
{
	if (bStaticItemPreview) return StaticItemPreviewInformation.ItemType;
	ULxItemBase* CurrentItem = GetCurrentItem();
	return CurrentItem ? CurrentItem->ItemType() : ELxItemType::None;
}

ULxItemBase* ULxItemGridWidget::GetCurrentItem() const
{
	if (bStaticItemPreview) return nullptr;
	return CurrentSlotData && CurrentSlotData->IsValid() ? CurrentSlotData->GetItem() : nullptr;
}

ULxSkillItem* ULxItemGridWidget::GetCurrentSkillItem() const
{
	return Cast<ULxSkillItem>(GetCurrentItem());
}

bool ULxItemGridWidget::UseItem() const
{
	if (bStaticItemPreview) return false;
	// 仓库格子只负责长期存放和拖拽物品，不响应右键使用。
	if (!CurrentSlotData
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::Warehouse
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::TreasureChest
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::Transaction)
	{
		return false;
	}

	// 技能必须统一通过技能释放组件处理；动画或持续释放仍占用时直接失败，避免绕过状态校验。
	if (GetItemType() == ELxItemType::Skill)
	{
		return TryReleaseSkillItemDirectly();
	}

	CurrentSlotData->ItemUse();

	return true;
}

bool ULxItemGridWidget::StartUseItem() const
{
	if (bStaticItemPreview) return false;
	// 仓库格子只负责长期存放和拖拽物品，不响应使用输入。
	if (!CurrentSlotData
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::Warehouse
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::TreasureChest
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::Transaction)
	{
		return false;
	}

	// 技能输入失败可能只是动画或持续释放仍占用，不能回退到物品自身入口绕过状态校验。
	if (GetItemType() == ELxItemType::Skill)
	{
		return TryStartUseSkillItem();
	}

	CurrentSlotData->StartUseItem();
	return true;
}

bool ULxItemGridWidget::EndUseItem() const
{
	if (bStaticItemPreview) return false;
	// 仓库格子只负责长期存放和拖拽物品，不响应使用输入。
	if (!CurrentSlotData
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::Warehouse
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::TreasureChest
		|| CurrentSlotData->GetSlotType() == ELxItemSlotType::Transaction)
	{
		return false;
	}

	// 技能抬起事件同样只允许由技能释放组件处理，保证整套输入状态使用同一个入口。
	if (GetItemType() == ELxItemType::Skill)
	{
		return TryEndUseSkillItem();
	}

	CurrentSlotData->EndUseItem();
	return true;
}

void ULxItemGridWidget::SetItemSlotData(ULxItemSlotData* InSlotData)
{
	SetCurrentSlotDataInternal(InSlotData);
}

bool ULxItemGridWidget::SetStaticItemPreview(FGameplayTag ItemID, int32 Count, bool bShowCount)
{
	// 先解除旧槽位与使用输入，静态预览不能留下可操作的真实物品引用。
	HideItemTooltip();
	SetCurrentSlotDataInternal(nullptr);
	ItemOwnerWindow.Reset();
	SetShortcutSelected(false);
	SetDragHoverSelected(false);
	bStaticItemPreview = true;
	StaticItemPreviewCount = FMath::Max(0, Count);
	bShowStaticItemPreviewCount = bShowCount;
	const FLxItemInformationBase* Information = ItemID.IsValid() ? LxItemConfig::GetItemData(ItemID) : nullptr;
	StaticItemPreviewInformation = Information ? *Information : FLxItemInformationBase();
	StaticItemPreviewInformation.ItemIDTag = ItemID;
	const FText& Name = StaticItemPreviewInformation.ItemDisplayName;
	const FText& Description = StaticItemPreviewInformation.ItemDisplayDescription;
	SetToolTipText(Name.IsEmpty() ? Description : Description.IsEmpty() ? Name
		: FText::Format(NSLOCTEXT("LxItemGrid", "StaticPreviewTooltip", "{0}\n{1}"), Name, Description));
	BroadcastGridDataChanged();
	return Information != nullptr;
}

void ULxItemGridWidget::ClearStaticItemPreview()
{
	if (!bStaticItemPreview) return;
	ResetStaticItemPreview();
	BroadcastGridDataChanged();
}

void ULxItemGridWidget::ResetStaticItemPreview()
{
	if (bStaticItemPreview) SetToolTipText(FText::GetEmpty());
	bStaticItemPreview = false;
	StaticItemPreviewInformation = FLxItemInformationBase();
	StaticItemPreviewCount = 0;
	bShowStaticItemPreviewCount = false;
}

void ULxItemGridWidget::SetShortcutSelected(bool bInSelected)
{
	if (bShortcutSelected == bInSelected)
	{
		return;
	}

	bShortcutSelected = bInSelected;
	BroadcastSelectedStateChanged();
}

void ULxItemGridWidget::SetDragHoverSelected(bool bInSelected)
{
	if (bDragHoverSelected == bInSelected)
	{
		return;
	}

	bDragHoverSelected = bInSelected;
	BroadcastSelectedStateChanged();
}

bool ULxItemGridWidget::ItemIsVaild() const
{
	return CurrentSlotData != nullptr && CurrentSlotData->IsValid();
}

UTexture2D* ULxItemGridWidget::GetDisplayIcon() const
{
	if (bStaticItemPreview && !StaticItemPreviewInformation.ItemIcon.IsNull())
		return StaticItemPreviewInformation.ItemIcon.LoadSynchronous();
	if (ItemIsVaild())
	{
		// 物品图标从基础物品结构体读取；没有配置时才回退到格子默认图标。
		const TSoftObjectPtr<UTexture2D> ItemIcon = CurrentSlotData->GetItem()->ItemIcon();
		if (!ItemIcon.IsNull())
		{
			return ItemIcon.LoadSynchronous();
		}
	}

	return DefaultIcon.IsNull() ? nullptr : DefaultIcon.LoadSynchronous();
}

FText ULxItemGridWidget::GetItemDisplayName() const
{
	if (bStaticItemPreview) return StaticItemPreviewInformation.ItemDisplayName;
	if (ItemIsVaild())
	{
		return CurrentSlotData->GetItem()->ItemDisplayName();
	}
	return FText::GetEmpty();
}

FText ULxItemGridWidget::GetItemDisplayDescription() const
{
	if (bStaticItemPreview) return StaticItemPreviewInformation.ItemDisplayDescription;
	if (ItemIsVaild())
	{
		return CurrentSlotData->GetItem()->ItemDisplayDescription();
	}
	return FText::GetEmpty();
}

void ULxItemGridWidget::SetDefaultIcon(UTexture2D* InDefaultIcon)
{
	DefaultIcon = InDefaultIcon;
	BroadcastGridDataChanged();
}

bool ULxItemGridWidget::GetEquipmentType(FGameplayTag& OutEquipmentType) const
{
	if (!CurrentSlotData || CurrentSlotData->GetSlotType() != ELxItemSlotType::Equipment)
	{
		return false;
	}
	
	OutEquipmentType = CurrentSlotData->GetItemTypeTag();

	return true;
}

FText ULxItemGridWidget::GetItemCount() const
{
	if (bCurrentChestSearch) return FText::GetEmpty();
	if (bAwaitingChestSearch) return FText::FromString(TEXT("?"));
	if (bStaticItemPreview) return bShowStaticItemPreviewCount ? FText::AsNumber(StaticItemPreviewCount) : FText::GetEmpty();
	// 交易格子仅显示图标和稀有度，真实库存数量统一展示在右侧商品详情。
	if (CurrentSlotData && CurrentSlotData->GetSlotType() == ELxItemSlotType::Transaction) return FText::GetEmpty();
	if (ItemIsVaild())
	{
		return CurrentSlotData->GetItem()->ItemCountText().ToFText();
	}
	return FLxString("").ToFText();
}

ELxItemRarityType ULxItemGridWidget::GetItemRarity() const
{
	if (bStaticItemPreview) return StaticItemPreviewInformation.ItemRarity;
	if (ItemIsVaild())
	{
		return CurrentSlotData->GetItem()->ItemRarity();
	}
	return ELxItemRarityType::None;
}

FReply ULxItemGridWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bStaticItemPreview) return FReply::Unhandled();
	// 仓库格子的拖拽会消费列表点击，先更新所属仓库的简要选择，再保持原拖拽流程。
	if (!InMouseEvent.IsControlDown() && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
		&& CurrentSlotData && CurrentSlotData->GetSlotType() == ELxItemSlotType::Warehouse)
	{
		ULxWarehouseWidget* WarehouseWindow = Cast<ULxWarehouseWidget>(ItemOwnerWindow.Get());
		if (!WarehouseWindow) WarehouseWindow = Cast<ULxWarehouseWidget>(GetOwningRoleWindow());
		if (WarehouseWindow) WarehouseWindow->SelectWarehouseSlot(CurrentSlotData);
	}
	// 商品拖拽会消费列表点击，普通左键需先同步详情和购买目标。
	if (!InMouseEvent.IsControlDown() && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton
		&& CurrentSlotData && CurrentSlotData->GetSlotType() == ELxItemSlotType::Transaction)
	{
		ULxTradeContainerWidget* TradeWindow = Cast<ULxTradeContainerWidget>(ItemOwnerWindow.Get());
		if (!TradeWindow) TradeWindow = Cast<ULxTradeContainerWidget>(GetOwningRoleWindow());
		if (TradeWindow) TradeWindow->SelectTradeSlot(CurrentSlotData);
	}
	// Ctrl 左键快速转移，Alt 右键继续用于拆分堆叠。
	if (InMouseEvent.IsControlDown() && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		RequestQuickItemAction(false);
		return FReply::Handled();
	}
	if (InMouseEvent.IsAltDown() && InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		FinishRightMouseUse(false);
		bSuppressRightMouseRelease = true;
		RequestQuickItemAction(true);
		return FReply::Handled().CaptureMouse(TakeWidget());
	}
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		FinishRightMouseUse(false);
		RightMouseUseSlot = CurrentSlotData;
		RightMouseUseItem = GetCurrentItem();
		RightMouseSkillCastComponent = Cast<ULxSkillItem>(RightMouseUseItem) ? ResolveGridTransaction() : nullptr;
		bStartedRightMouseUse = StartUseItem();
		if (ULxSkillItem* SkillItem = Cast<ULxSkillItem>(RightMouseUseItem)) RightMouseUseSkill = SkillItem->GetSkillObject();
		if (!bStartedRightMouseUse || CurrentSlotData != RightMouseUseSlot || GetCurrentItem() != RightMouseUseItem)
		{
			FinishRightMouseUse(false);
			return FReply::Unhandled();
		}
		return FReply::Handled().CaptureMouse(TakeWidget());
	}

	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && ItemIsVaild() && CurrentSlotData->ItemIsLeave())
	{
		return UWidgetBlueprintLibrary::DetectDragIfPressed(InMouseEvent, this, EKeys::LeftMouseButton).NativeReply;
	}

	// return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	return FReply::Handled();
}

FReply ULxItemGridWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bStaticItemPreview) return FReply::Unhandled();
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		const bool bHandled = bSuppressRightMouseRelease || bStartedRightMouseUse;
		FinishRightMouseUse(true);
		return bHandled ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
	}

	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

FReply ULxItemGridWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bStaticItemPreview) return FReply::Unhandled();
	return Super::NativeOnMouseButtonDoubleClick(InGeometry, InMouseEvent);
}

void ULxItemGridWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	FinishRightMouseUse(false);
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

void ULxItemGridWidget::FinishRightMouseUse(bool bReleased)
{
	const bool bHadStartedUse = bStartedRightMouseUse;
	ULxItemSlotData* OriginalSlot = RightMouseUseSlot;
	ULxItemBase* OriginalItem = RightMouseUseItem;
	ULxSkill* OriginalSkill = RightMouseUseSkill;
	ULxCharacterDataTransactionComponent* OriginalComponent = RightMouseSkillCastComponent.Get();
	const bool bCanComplete = bReleased && !bSuppressRightMouseRelease && bHadStartedUse
		&& IsValid(OriginalItem) && OriginalSlot && OriginalSlot == CurrentSlotData
		&& OriginalSlot->GetItem() == OriginalItem && OriginalItem->ItemIsValid();
	// 先清理输入状态，避免结束技能或物品回调再次进入格子时重复执行。
	bSuppressRightMouseRelease = false;
	bStartedRightMouseUse = false;
	RightMouseUseSlot = nullptr;
	RightMouseUseItem = nullptr;
	RightMouseUseSkill = nullptr;
	RightMouseSkillCastComponent.Reset();
	if (!bHadStartedUse) return;
	if (Cast<ULxSkillItem>(OriginalItem))
	{
		if (IsValid(OriginalSkill) && IsValid(OriginalComponent))
		{
			const FLxSkillCastContext Context = GetOwningPlayerPawn() == OriginalComponent->GetOwner()
				? MakeSkillCastContextForWidget(this, OriginalComponent, OriginalItem)
				: OriginalComponent->MakeSkillCastContext(OriginalItem);
			OriginalComponent->HandleSkillReleaseInput(OriginalSkill,
				bCanComplete ? ELxSkillReleaseInputState::End : ELxSkillReleaseInputState::Cancel, Context);
		}
	}
	else if (bCanComplete)
	{
		// 普通物品只在来源实例仍一致的真正抬起事件中使用；取消路径不能调用 ItemUseEnd。
		OriginalSlot->EndUseItem();
	}
}

void ULxItemGridWidget::CancelWidgetItemUse()
{
	FinishRightMouseUse(false);
}

void ULxItemGridWidget::NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent,
	UDragDropOperation*& OutOperation)
{
	if (bStaticItemPreview)
	{
		OutOperation = nullptr;
		return;
	}
	Super::NativeOnDragDetected(InGeometry, InMouseEvent, OutOperation);

	// 拖拽发起时，判断当前格子是否为空，或者当前格子类型为不可拖拽的格子
	if (!ItemIsVaild() || !CurrentSlotData->ItemIsLeave())
	{
		OutOperation = nullptr;
		return;
	}
	// 开始拖动物品时立即关闭悬浮详情，避免旧弹窗遮挡放置目标。
	HideItemTooltip();
	// 创建拖拽事件信息对象
	ULxItemDragInfo* DragOperation = NewObject<ULxItemDragInfo>(this);
	if (DragOperation == nullptr)
	{
		OutOperation = nullptr;
		return;
	}

	// 设置拖拽信息对象参数
	DragOperation->SourceSlot = CurrentSlotData;

	// 创建拖拽时图标
	if (ItemDragIconWidgetClass)
	{
		if (ULxItemDragIconWidget* DragVisual = CreateWidget<ULxItemDragIconWidget>(this, ItemDragIconWidgetClass))
		{
			DragVisual->SetIcon(GetDisplayIcon());
			DragOperation->DefaultDragVisual = DragVisual;
		}
	}

	OutOperation = DragOperation;
}

void ULxItemGridWidget::NativeOnDragEnter(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	if (bStaticItemPreview) return;
	Super::NativeOnDragEnter(InGeometry, InDragDropEvent, InOperation);
	SetDragHoverSelected(ShouldSelectForDragHover(InOperation));
}

void ULxItemGridWidget::NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	if (bStaticItemPreview) return;
	SetDragHoverSelected(false);
	Super::NativeOnDragLeave(InDragDropEvent, InOperation);
}

bool ULxItemGridWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	if (bStaticItemPreview) return false;
	SetDragHoverSelected(false);

	const ULxItemDragInfo* DragOperation = Cast<ULxItemDragInfo>(InOperation);
	// 判断拖拽事件处理参数是否有效 拖拽数据对象 本格子槽位指针  发起方槽位指针
	if (DragOperation == nullptr || CurrentSlotData == nullptr || DragOperation->SourceSlot == nullptr)
	{
		return Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);
	}

	// 判断拖拽双方是否是同一个格子
	if (DragOperation->SourceSlot == CurrentSlotData)
	{
		return false;
	}

	// 交易槽位只把拖放当作买卖指令，因此要先于普通槽位的进入规则处理。
	if (TryHandleTradeDrop(DragOperation->SourceSlot))
	{
		return true;
	}

	if (!CurrentSlotData->ItemIsEnter())
	{
		return false;
	}

	// 宝箱来源只通过受校验的背包服务取出，路由失败不能回落为本地通用交换。
	if (DragOperation->SourceSlot->GetSlotType() == ELxItemSlotType::TreasureChest)
	{
		return CurrentSlotData->GetSlotType() == ELxItemSlotType::Backpack
			&& TryHandleServerSlotDrop(DragOperation->SourceSlot);
	}
	if (TryHandleServerSlotDrop(DragOperation->SourceSlot))
	{
		return true;
	}

	// 调用槽位类型的接口进行堆叠
	switch (CurrentSlotData->ItemEnterToThis(DragOperation->SourceSlot))
	{
		case ELxItemSlotDropResult::Swapped:
		case ELxItemSlotDropResult::StackedAll:
		case ELxItemSlotDropResult::StackedPartial:
		case ELxItemSlotDropResult::EnterSuccess:
			return true;
		default:
			return false;
	}
}

void ULxItemGridWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bStaticItemPreview) return;
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	if (ShouldShowItemTooltip()) ShowItemTooltip(InMouseEvent.GetScreenSpacePosition());
}

FReply ULxItemGridWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bStaticItemPreview) return FReply::Unhandled();
	if (ShouldShowItemTooltip())
	{
		const FVector2D MousePos = UWidgetLayoutLibrary::GetMousePositionOnViewport(GetWorld());
		UpdateItemTooltipPosition(MousePos);
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

void ULxItemGridWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	if (bStaticItemPreview) return;
	Super::NativeOnMouseLeave(InMouseEvent);
	// 给鼠标移入独立详情弹窗留出时间，拖拽和物品失效仍走立即关闭。
	if (ShouldShowItemTooltip())
		if (ULxUIManager* UIManager = GetUIManager()) UIManager->RequestHideItemTooltip();
}

ULxUIManager* ULxItemGridWidget::GetUIManager() const
{
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	if (!LocalPlayer)
	{
		return nullptr;
	}

	const ULxLocalPlayerSubsystem* LocalPlayerSubsystem = ULxLocalPlayerSubsystem::GetFromLocalPlayer(LocalPlayer);
	if (!LocalPlayerSubsystem)
	{
		return nullptr;
	}

	return LocalPlayerSubsystem->GetUIManager();
}

void ULxItemGridWidget::ShowItemTooltip(const FVector2D& InMouseScreenPosition) const
{
	if (!CurrentSlotData || !CurrentSlotData->IsValid() || !CurrentSlotData->GetItem())
	{
		HideItemTooltip();
		return;
	}

	if (ULxUIManager* UIManager = GetUIManager())
	{
		UIManager->ShowItemTooltipWithValue(CurrentSlotData->GetItem(), CurrentSlotData->GetItemValue(), true, InMouseScreenPosition);
	}
}

void ULxItemGridWidget::UpdateItemTooltipPosition(const FVector2D& InMouseScreenPosition) const
{
	if (!CurrentSlotData || !CurrentSlotData->IsValid() || !CurrentSlotData->GetItem())
	{
		HideItemTooltip();
		return;
	}

	if (ULxUIManager* UIManager = GetUIManager())
	{
		UIManager->UpdateItemTooltipPosition(InMouseScreenPosition);
	}
}

void ULxItemGridWidget::HideItemTooltip() const
{
	if (ULxUIManager* UIManager = GetUIManager())
	{
		UIManager->HideItemTooltip();
	}
}

void ULxItemGridWidget::InitItemData(UObject* ListItemObject)
{
	const bool bWasSearching = bCurrentChestSearch;
	bAwaitingChestSearch = false;
	bCurrentChestSearch = false;
	ULxItemSlotData* NewSlotData = nullptr;

	if (ULxItemUIData* BackpackData = Cast<ULxItemUIData>(ListItemObject))
	{
		NewSlotData = BackpackData->m_pSlotData;
		ItemOwnerWindow = BackpackData->ItemOwnerWindow;
		bAwaitingChestSearch = BackpackData->bAwaitingChestSearch;
		bCurrentChestSearch = BackpackData->bCurrentChestSearch;
	}
	else ItemOwnerWindow.Reset();

	if (bWasSearching != bCurrentChestSearch) ForceVolatile(bCurrentChestSearch);
	SetCurrentSlotDataInternal(NewSlotData);
}

void ULxItemGridWidget::SetItemOwnerWindow(ULxUIBaseObject* InWindow)
{
	ItemOwnerWindow = bStaticItemPreview ? nullptr : InWindow;
}

bool ULxItemGridWidget::RequestQuickItemAction(bool bSplitStack)
{
	if (bStaticItemPreview) return false;
    // 宝箱和商品格可以发起快捷交接，拆分仍只允许背包与仓库的实际存储格。
    const bool bSupportedSource = bSplitStack ? LxSafeItemOperations::IsSupportedSlot(CurrentSlotData)
        : LxSafeItemOperations::IsQuickTransferSourceSlot(CurrentSlotData);
    if (!bSupportedSource
		|| !LxSafeItemOperations::IsSupportedItem(GetCurrentItem())) return false;
	ULxUIBaseObject* SourceWindow = ItemOwnerWindow.Get();
	if (!SourceWindow) SourceWindow = GetOwningRoleWindow();
	OnQuickItemActionRequested.Broadcast(CurrentSlotData, bSplitStack);
	OnQuickItemAction(CurrentSlotData, bSplitStack);
	ULxUIManager* Layout = SourceWindow ? SourceWindow->GetOwningUIManager() : GetUIManager();
	ULxItemOperationUIRouter* Router = Layout ? Layout->GetItemOperationRouter() : nullptr;
	return Router && (bSplitStack ? Router->OpenSplitWindow(SourceWindow, CurrentSlotData)
		: Router->RequestQuickTransfer(SourceWindow, CurrentSlotData));
}

bool ULxItemGridWidget::TryHandleTradeDrop(ULxItemSlotData* SourceSlot)
{
	if (CurrentSlotData == nullptr || SourceSlot == nullptr)
	{
		return false;
	}

	if (SourceSlot->GetSlotIndex() == INDEX_NONE || CurrentSlotData->GetSlotIndex() == INDEX_NONE)
	{
		return false;
	}

	ALxPlayerController* PlayerController = Cast<ALxPlayerController>(GetOwningPlayer());
	if (PlayerController == nullptr)
	{
		return false;
	}

	if (SourceSlot->GetSlotType() == ELxItemSlotType::Transaction && CurrentSlotData->GetSlotType() == ELxItemSlotType::Backpack)
	{
		if (ULxTradeContainerInteractionComponent* TradeComponent = Cast<ULxTradeContainerInteractionComponent>(SourceSlot->GetOuter()))
		{
			if (TradeComponent->GetOwner() == nullptr)
			{
				return false;
			}

			PlayerController->ServerBuyTradeSlotToBackpackSlot(
				TradeComponent->GetOwner(),
				TradeComponent->GetRuntimeNodeIndex(), TradeComponent->GetInteractionTreeRevision(),
				SourceSlot->GetSlotIndex(),
				CurrentSlotData->GetSlotIndex());
			return true;
		}
	}

	if (CurrentSlotData->GetSlotType() == ELxItemSlotType::Transaction && SourceSlot->GetSlotType() == ELxItemSlotType::Backpack)
	{
		if (ULxTradeContainerInteractionComponent* TradeComponent = Cast<ULxTradeContainerInteractionComponent>(CurrentSlotData->GetOuter()))
		{
			if (TradeComponent->GetOwner() == nullptr)
			{
				return false;
			}

			PlayerController->ServerSellBackpackSlot(
				TradeComponent->GetOwner(), TradeComponent->GetRuntimeNodeIndex(), TradeComponent->GetInteractionTreeRevision(), SourceSlot->GetSlotIndex());
			return true;
		}
	}

	return false;
}

bool ULxItemGridWidget::TryHandleServerSlotDrop(ULxItemSlotData* SourceSlot)
{
	if (CurrentSlotData == nullptr || SourceSlot == nullptr)
	{
		return false;
	}

	const bool bSourceBackpack = SourceSlot->GetSlotType() == ELxItemSlotType::Backpack;
	const bool bSourceWarehouse = SourceSlot->GetSlotType() == ELxItemSlotType::Warehouse;
	const bool bSourceTreasureChest = SourceSlot->GetSlotType() == ELxItemSlotType::TreasureChest;
	const bool bTargetBackpack = CurrentSlotData->GetSlotType() == ELxItemSlotType::Backpack;
	const bool bTargetWarehouse = CurrentSlotData->GetSlotType() == ELxItemSlotType::Warehouse;
	const bool bSourceEquipment = SourceSlot->GetSlotType() == ELxItemSlotType::Equipment;
	const bool bTargetEquipment = CurrentSlotData->GetSlotType() == ELxItemSlotType::Equipment;
	if ((bSourceEquipment && bTargetBackpack) || (bSourceBackpack && bTargetEquipment))
	{
		// 客户端只提交索引，服务器从本角色容器重新取出真实物品并执行完整换装事务。
		if (auto* Controller = Cast<ALxPlayerController>(GetOwningPlayer()))
		{
			Controller->ServerMoveEquipmentSlot(bSourceEquipment, SourceSlot->GetSlotIndex(), CurrentSlotData->GetSlotIndex());
			return true;
		}
		return false;
	}
	const bool bMoveToWarehouse = bSourceBackpack && bTargetWarehouse;
	const bool bMoveToBackpack = bSourceWarehouse && bTargetBackpack;
	const bool bMoveTreasureChestToBackpack = bSourceTreasureChest && bTargetBackpack;
	const bool bMoveWithinBackpack = bSourceBackpack && bTargetBackpack;
	const bool bMoveWithinWarehouse = bSourceWarehouse && bTargetWarehouse;
	if (!bMoveToWarehouse && !bMoveToBackpack && !bMoveTreasureChestToBackpack && !bMoveWithinBackpack && !bMoveWithinWarehouse)
	{
		return false;
	}

	if (SourceSlot->GetSlotIndex() == INDEX_NONE || CurrentSlotData->GetSlotIndex() == INDEX_NONE)
	{
		return false;
	}

	ALxPlayerController* PlayerController = Cast<ALxPlayerController>(GetOwningPlayer());
	if (PlayerController == nullptr)
	{
		return false;
	}

	if (bMoveWithinBackpack)
	{
		PlayerController->ServerMoveBackpackSlot(SourceSlot->GetSlotIndex(), CurrentSlotData->GetSlotIndex());
		return true;
	}

	if (bMoveTreasureChestToBackpack)
	{
		ULxTreasureChestInteractionComponent* TreasureChestComponent = Cast<ULxTreasureChestInteractionComponent>(SourceSlot->GetOuter());
		if (TreasureChestComponent == nullptr || TreasureChestComponent->GetOwner() == nullptr)
		{
			return false;
		}

		PlayerController->ServerMoveTreasureChestSlotToBackpack(
			TreasureChestComponent->GetOwner(),
			TreasureChestComponent->GetRuntimeNodeIndex(), TreasureChestComponent->GetInteractionTreeRevision(),
			SourceSlot->GetSlotIndex(),
			CurrentSlotData->GetSlotIndex());
		return true;
	}

	ULxWarehouseInteractionComponent* WarehouseComponent = nullptr;
	if (bSourceWarehouse)
	{
		WarehouseComponent = Cast<ULxWarehouseInteractionComponent>(SourceSlot->GetOuter());
	}
	else if (bTargetWarehouse)
	{
		WarehouseComponent = Cast<ULxWarehouseInteractionComponent>(CurrentSlotData->GetOuter());
	}

	if (WarehouseComponent == nullptr || WarehouseComponent->GetOwner() == nullptr || PlayerController == nullptr)
	{
		return false;
	}

	if (bMoveWithinWarehouse)
	{
		PlayerController->ServerMoveWarehouseSlot(
			WarehouseComponent->GetOwner(),
			WarehouseComponent->GetRuntimeNodeIndex(), WarehouseComponent->GetInteractionTreeRevision(),
			SourceSlot->GetSlotIndex(),
			CurrentSlotData->GetSlotIndex());
		return true;
	}

	PlayerController->ServerMoveItemBetweenBackpackAndWarehouse(
		WarehouseComponent->GetOwner(),
		WarehouseComponent->GetRuntimeNodeIndex(), WarehouseComponent->GetInteractionTreeRevision(),
		SourceSlot->GetSlotIndex(),
		CurrentSlotData->GetSlotIndex(),
		bMoveToWarehouse);
	return true;
}

ULxCharacterDataTransactionComponent* ULxItemGridWidget::ResolveGridTransaction() const
{
	const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwningPlayerPawn());
	return OwnerCharacter ? OwnerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
}

bool ULxItemGridWidget::TryReleaseSkillItemDirectly() const
{
	ULxSkillItem* SkillItem = GetCurrentSkillItem();
	ULxCharacterDataTransactionComponent* SkillCastComponent = ResolveGridTransaction();
	if (!SkillItem || !SkillCastComponent)
	{
		return false;
	}

	ULxSkill* Skill = SkillItem->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	return SkillCastComponent->HandleSkillReleaseInput(
		Skill,
		Skill->GetDirectReleaseInputState(),
		MakeSkillCastContextForWidget(this, SkillCastComponent, SkillItem));
}

bool ULxItemGridWidget::TryStartUseSkillItem() const
{
	ULxSkillItem* SkillItem = GetCurrentSkillItem();
	ULxCharacterDataTransactionComponent* SkillCastComponent = ResolveGridTransaction();
	if (!SkillItem || !SkillCastComponent)
	{
		return false;
	}

	ULxSkill* Skill = SkillItem->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	return SkillCastComponent->HandleSkillReleaseInput(
		Skill,
		ELxSkillReleaseInputState::Start,
		MakeSkillCastContextForWidget(this, SkillCastComponent, SkillItem));
}

bool ULxItemGridWidget::TryEndUseSkillItem() const
{
	ULxSkillItem* SkillItem = GetCurrentSkillItem();
	ULxCharacterDataTransactionComponent* SkillCastComponent = ResolveGridTransaction();
	if (!SkillItem || !SkillCastComponent)
	{
		return false;
	}

	ULxSkill* Skill = SkillItem->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	return SkillCastComponent->HandleSkillReleaseInput(
		Skill,
		ELxSkillReleaseInputState::End,
		MakeSkillCastContextForWidget(this, SkillCastComponent, SkillItem));
}

void ULxItemGridWidget::SetCurrentSlotDataInternal(ULxItemSlotData* InSlotData)
{
	ResetStaticItemPreview();
	if (bStartedRightMouseUse && (InSlotData != RightMouseUseSlot
		|| !InSlotData || InSlotData->GetItem() != RightMouseUseItem)) FinishRightMouseUse(false);

	if (CurrentSlotData)
	{
		CurrentSlotData->OnItemDataChanged.RemoveAll(this);
	}

	CurrentSlotData = InSlotData;

	if (CurrentSlotData)
	{
		CurrentSlotData->OnItemDataChanged.RemoveAll(this);
		CurrentSlotData->OnItemDataChanged.AddUObject(this, &ULxItemGridWidget::HandleCurrentSlotChanged);
	}

	BroadcastGridDataChanged();
}


void ULxItemGridWidget::HandleCurrentSlotChanged(ULxItemBase* InItemData) 
{
	if (bStartedRightMouseUse && (InItemData != RightMouseUseItem
		|| !InItemData || !InItemData->ItemIsValid())) FinishRightMouseUse(false);

	BroadcastGridDataChanged();
}

void ULxItemGridWidget::HandleCurrentItemChanged(ULxItemBase* Item)
{
	BroadcastItemCountChanged();
}

void ULxItemGridWidget::BroadcastGridDataChanged()
{
	RequestUIRefresh();
}

void ULxItemGridWidget::BroadcastItemCountChanged()
{
	// 只有数量变化时避免重刷整块显示，蓝图只更新数量文本即可。
	OnItemCountUpdated(GetItemCount());
}

bool ULxItemGridWidget::ShouldSelectForDragHover(UDragDropOperation* InOperation) const
{
	const ULxItemDragInfo* DragOperation = Cast<ULxItemDragInfo>(InOperation);
	return DragOperation
		&& CurrentSlotData
		&& DragOperation->SourceSlot
		&& DragOperation->SourceSlot != CurrentSlotData
		&& CurrentSlotData->ItemIsEnter();
}

void ULxItemGridWidget::BroadcastSelectedStateChanged()
{
	OnSelectedStateUpdated(IsSelected(), bShortcutSelected, bDragHoverSelected);
}

void ULxItemGridWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (bStaticItemPreview)
	{
		// 复用蓝图已有的图标与品质刷新事件，不把预览当作有效槽位或运行时物品。
		OnItemDisplayUpdated(GetDisplayIcon(), GetItemDisplayName(), GetItemDisplayDescription(), GetItemCount(), GetItemRarity());
		return;
	}
	if (CurrentSlotData && CurrentSlotData->GetSlotType() == ELxItemSlotType::Transaction)
	{
		// 商品格子只保留图标与稀有度；清除旧购买遮罩，购买条件由右侧详情反馈。
		OnTradeRequirementUpdated(true);
	}

	FGameplayTag EquipmentType;
	if (!ItemIsVaild() && GetEquipmentType(EquipmentType))
	{
		// 先通过统一显示事件应用预设默认图标，再由蓝图按装备部位补充空槽位表现。
		OnItemDisplayUpdated(GetDisplayIcon(), FText::GetEmpty(), FText::GetEmpty(), FText::GetEmpty(), ELxItemRarityType::None);
		OnEmptyEquipmentSlotUpdated(true, EquipmentType);
		return;
	}
	if (!ItemIsVaild())
	{
		// 空非装备槽位同样通过统一显示事件应用默认图标并清空旧物品信息。
		OnItemDisplayUpdated(GetDisplayIcon(), FText::GetEmpty(), FText::GetEmpty(), FText::GetEmpty(), ELxItemRarityType::None);
		OnEmptyEquipmentSlotUpdated(false, EquipmentType);
		return;
	}

	// 槽位或物品对象变化时，蓝图需要同时刷新图标、名称、描述和数量。
	OnItemDisplayUpdated(GetDisplayIcon(), GetItemDisplayName(), GetItemDisplayDescription(), GetItemCount(), GetItemRarity());
}
