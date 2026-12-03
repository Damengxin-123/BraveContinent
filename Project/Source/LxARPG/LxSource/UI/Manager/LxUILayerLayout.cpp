#include "LxUILayerLayout.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Widgets/Layout/SBox.h"
#include "LxUIManager.h"
#include "LxARPG/LxSource/UI/Backpack/LxBackpackWidget.h"
#include "LxARPG/LxSource/UI/Buff/LxBuffWidget.h"
#include "LxARPG/LxSource/UI/CharacterAttributeUI/LxAttributeWidget.h"
#include "LxARPG/LxSource/UI/CharacterHUD/LxCharacterStatusWidget.h"
#include "LxARPG/LxSource/UI/Chat/LxChatWidget.h"
#include "LxARPG/LxSource/UI/Interaction/LxDialogueInteractionWidget.h"
#include "LxARPG/LxSource/UI/Interaction/LxInteractionEntranceWidget.h"
#include "LxARPG/LxSource/UI/ItemInfo/LxItemTooltipWidget.h"
#include "LxARPG/LxSource/UI/Minimap/LxMinimapWidget.h"
#include "LxARPG/LxSource/UI/Profession/LxProfessionWidget.h"
#include "LxARPG/LxSource/UI/Quest/LxQuestDetailWidget.h"
#include "LxARPG/LxSource/UI/Quest/LxQuestSummaryWidget.h"
#include "LxARPG/LxSource/UI/ShortcutBar/LxShortcutBarWidget.h"
#include "LxARPG/LxSource/UI/SkillBackpack/LxSkillBackpackWidget.h"
#include "LxARPG/LxSource/UI/Trade/LxTradeContainerWidget.h"
#include "LxARPG/LxSource/UI/TreasureChest/LxTreasureChestWidget.h"
#include "LxARPG/LxSource/UI/Warehouse/LxWarehouseWidget.h"

namespace
{
	/** 根据原生控件类型沿用原画板的 HUD 注册规则。 */
	ELxHUDUIFunction GetHUDFunction(const ULxUIBaseObject& Widget)
	{
		if (Widget.IsA<ULxCharacterStatusWidget>()) return ELxHUDUIFunction::CharacterStatus;
		if (Widget.IsA<ULxShortcutBarWidget>()) return ELxHUDUIFunction::ShortcutBar;
		if (Widget.IsA<ULxBuffWidget>()) return ELxHUDUIFunction::Buff;
		if (Widget.IsA<ULxChatWidget>()) return ELxHUDUIFunction::Chat;
		if (Widget.IsA<ULxQuestSummaryWidget>()) return ELxHUDUIFunction::QuestSummary;
		if (Widget.IsA<ULxMinimapWidget>()) return ELxHUDUIFunction::Minimap;
		return ELxHUDUIFunction::Custom;
	}

	/** 角色面板功能决定原有开关键，自定义窗口可由蓝图显式注册输入。 */
	ELxCharacterPanelUIFunction GetPanelFunction(const ULxUIBaseObject& Widget)
	{
		if (Widget.IsA<ULxBackpackWidget>()) return ELxCharacterPanelUIFunction::Backpack;
		if (Widget.IsA<ULxAttributeWidget>()) return ELxCharacterPanelUIFunction::CharacterAttribute;
		if (Widget.IsA<ULxSkillBackpackWidget>()) return ELxCharacterPanelUIFunction::SkillBackpack;
		if (Widget.IsA<ULxProfessionWidget>()) return ELxCharacterPanelUIFunction::Profession;
		if (Widget.IsA<ULxQuestDetailWidget>()) return ELxCharacterPanelUIFunction::QuestDetail;
		return ELxCharacterPanelUIFunction::Custom;
	}

	/** 识别现有交互入口和业务窗口，装饰控件不会注册进交互流程。 */
	TOptional<ELxInteractionUIFunction> GetInteractionFunction(const ULxUIBaseObject& Widget)
	{
		if (Widget.IsA<ULxInteractionEntranceWidget>()) return ELxInteractionUIFunction::InteractionEntrance;
		if (Widget.IsA<ULxDialogueInteractionWidget>()) return ELxInteractionUIFunction::Dialogue;
		if (Widget.IsA<ULxWarehouseWidget>()) return ELxInteractionUIFunction::Warehouse;
		if (Widget.IsA<ULxTreasureChestWidget>()) return ELxInteractionUIFunction::TreasureChest;
		if (Widget.IsA<ULxTradeContainerWidget>()) return ELxInteractionUIFunction::TradeContainer;
		return {};
	}
}

void ULxUILayerLayout::RegisterWith(ULxUIManager& Manager)
{
	// 配置归分层蓝图类，嵌入总布局器的控件模板可能还保留旧的实例默认值。
	const ELxUILayerType Layer = GetDefault<ULxUILayerLayout>(GetClass())->LayoutLayer;
	if (LayoutWidgets.IsEmpty() && WidgetTree)
	{
		WidgetTree->ForEachWidget([this](UWidget* Widget)
		{
			if (auto* BusinessWidget = Cast<ULxUIBaseObject>(Widget)) LayoutWidgets.Add(BusinessWidget);
		});
	}

	TArray<FLxHUDUIRegistration> HUD;
	TArray<FLxCharacterPanelUIRegistration> Panels;
	TArray<FLxInteractionUIRegistration> Interaction;
	TArray<FLxPopupUIRegistration> Popup;
	for (ULxUIBaseObject* Widget : LayoutWidgets)
	{
		if (!IsValid(Widget)) continue;
		switch (Layer)
		{
		case ELxUILayerType::HUD:
			if (const ELxHUDUIFunction Function = GetHUDFunction(*Widget); Function != ELxHUDUIFunction::Custom)
			{
				HUD.Add({Widget, Function});
			}
			break;
		case ELxUILayerType::Panel:
			Widget->SetVisibility(ESlateVisibility::Collapsed);
			Panels.Add({Widget, GetPanelFunction(*Widget)});
			break;
		case ELxUILayerType::Interaction:
			if (const TOptional<ELxInteractionUIFunction> Function = GetInteractionFunction(*Widget))
			{
				Interaction.Add({Widget, Function.GetValue()});
			}
			break;
		case ELxUILayerType::Popup:
			Popup.Add({Widget, ELxPopupUIFunction::Custom});
			break;
		case ELxUILayerType::Tooltip:
			if (Widget->IsA<ULxItemTooltipWidget>()) Popup.Add({Widget, ELxPopupUIFunction::ItemTooltip});
			break;
		default:
			break;
		}
	}
	if (!HUD.IsEmpty()) Manager.RegisterHUDWidgets(HUD);
	if (!Panels.IsEmpty()) Manager.RegisterCharacterPanelWidgets(Panels);
	if (!Interaction.IsEmpty()) Manager.RegisterInteractionWidgets(Interaction);
	if (!Popup.IsEmpty()) Manager.RegisterPopupWidgets(Popup);
}

const UCanvasPanelSlot* ULxUILayerLayout::FindDynamicWindowSlot(const UClass* WindowClass) const
{
	return WindowPreviewHost && GetDefault<ULxUILayerLayout>(GetClass())->PreviewWindowClass.Get() == WindowClass
		? Cast<UCanvasPanelSlot>(WindowPreviewHost->Slot) : nullptr;
}

TSharedRef<SWidget> ULxUILayerLayout::RebuildWidget()
{
	const TSharedRef<SWidget> Layout = Super::RebuildWidget();
#if WITH_EDITOR
	const auto PreviewClass = GetDefault<ULxUILayerLayout>(GetClass())->PreviewWindowClass;
	if (!IsDesignTime() || !PreviewClass)
	{
		return Layout;
	}

	auto* Host = Cast<USizeBox>(GetWidgetFromName(GET_MEMBER_NAME_CHECKED(ULxUILayerLayout, WindowPreviewHost)));
	// 只有原生尺寸框的缓存 Slate 控件确定是 SBox，且已有蓝图内容应优先保留。
	if (!Host || Host->GetClass() != USizeBox::StaticClass() || Host->GetContent())
	{
		return Layout;
	}
	const TSharedPtr<SBox> PreviewBox = StaticCastSharedPtr<SBox>(Host->GetCachedWidget());
	if (!PreviewBox)
	{
		return Layout;
	}

	// 预览没有蓝图模板。独立持有它，设计器只允许选中有模板的尺寸框。
	auto* Preview = NewObject<ULxUIBaseObject>(GetTransientPackage(), PreviewClass, NAME_None, RF_Transient);
	Preview->SetDesignerFlags(GetDesignerFlags());
	if (Preview->Initialize())
	{
		if (UWidget* PreviewRoot = Preview->GetRootWidget())
		{
			UWidgetTree::ForWidgetAndChildren(PreviewRoot, [](UWidget* Widget)
			{
				const ESlateVisibility Visibility = Widget->GetVisibility();
				if (Visibility == ESlateVisibility::Collapsed || Visibility == ESlateVisibility::Hidden)
				{
					Widget->bHiddenInDesigner = true;
				}
			});
		}
		PreviewBox->SetContent(
			SNew(SBox)
			.Visibility(EVisibility::HitTestInvisible)
			[Preview->TakeWidget()]);
	}
#endif
	return Layout;
}
