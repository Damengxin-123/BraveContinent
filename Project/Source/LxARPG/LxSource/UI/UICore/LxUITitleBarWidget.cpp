#include "LxUITitleBarWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"

void ULxUITitleBarWidget::SetTargetUIObject(ULxUIBaseObject* InTargetUIObject)
{
	TargetUIObject = InTargetUIObject;
}

ULxUIBaseObject* ULxUITitleBarWidget::GetTargetUIObject() const
{
	if (IsValid(TargetUIObject))
	{
		return TargetUIObject;
	}

	const UWidget* CurrentWidget = this;
	TSet<const UWidget*> VisitedWidgets;
	while (IsValid(CurrentWidget) && !VisitedWidgets.Contains(CurrentWidget))
	{
		VisitedWidgets.Add(CurrentWidget);
		UWidget* ParentWidget = CurrentWidget->GetParent();
		if (!ParentWidget)
		{
			// 布局根节点没有面板父级，需通过所属控件树跨越用户控件边界。
			const UWidgetTree* OwningTree = CurrentWidget->GetTypedOuter<UWidgetTree>();
			ParentWidget = OwningTree ? Cast<UUserWidget>(OwningTree->GetOuter()) : nullptr;
		}

		if (ULxUIBaseObject* ParentUI = Cast<ULxUIBaseObject>(ParentWidget); IsValid(ParentUI))
		{
			return ParentUI;
		}
		CurrentWidget = ParentWidget;
	}

	return nullptr;
}

bool ULxUITitleBarWidget::CloseTargetUI()
{
	ULxUIBaseObject* TargetUI = GetTargetUIObject();
	if (!TargetUI)
	{
		OnTargetCloseCompleted(false);
		return false;
	}

	EndTitleBarDrag();
	TargetUI->CloseUIDisplay();
	OnTargetCloseCompleted(true);
	return true;
}

void ULxUITitleBarWidget::SetTitlePresentation(const FText& InTitle, const FText& InSubtitle)
{
	WindowTitle = InTitle;
	WindowSubtitle = InSubtitle;
	RefreshTitlePresentation();
}

void ULxUITitleBarWidget::SetTitleCloseButtonVisible(bool bVisible)
{
	bShowTitleCloseButton = bVisible;
	RefreshTitlePresentation();
}

void ULxUITitleBarWidget::SetTitleDragEnabled(bool bEnabled)
{
	bEnableDrag = bEnabled;
	if (!bEnabled) EndTitleBarDrag();
}

void ULxUITitleBarWidget::RefreshTitlePresentation()
{
	if (WindowTitleText) WindowTitleText->SetText(WindowTitle);
	if (WindowSubtitleText)
	{
		WindowSubtitleText->SetText(WindowSubtitle);
		WindowSubtitleText->SetVisibility(WindowSubtitle.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (WindowCloseButton)
	{
		WindowCloseButton->SetVisibility(bShowTitleCloseButton ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		WindowCloseButton->SetToolTipText(NSLOCTEXT("LxUITitleBar", "CloseWindow", "关闭窗口"));
	}
	OnTitlePresentationUpdated(WindowTitle, WindowSubtitle, bShowTitleCloseButton);
}

void ULxUITitleBarWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	RefreshTitlePresentation();
}

void ULxUITitleBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (WindowCloseButton) WindowCloseButton->OnClicked.AddUniqueDynamic(this, &ULxUITitleBarWidget::HandleWindowCloseButtonClicked);
	RefreshTitlePresentation();
}

void ULxUITitleBarWidget::HandleWindowCloseButtonClicked()
{
	CloseTargetUI();
}

FReply ULxUITitleBarWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bEnableDrag && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (ULxUIBaseObject* TargetUI = GetTargetUIObject())
		{
			DragTargetUIObject = TargetUI;
			bIsDraggingTitleBar = true;
			TargetUI->BeginUIDrag(InMouseEvent.GetScreenSpacePosition());
			return FReply::Handled().CaptureMouse(TakeWidget());
		}
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply ULxUITitleBarWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (ULxUIBaseObject* DragTarget = DragTargetUIObject.Get(); bIsDraggingTitleBar && DragTarget)
	{
		DragTarget->UpdateUIDrag(InMouseEvent.GetScreenSpacePosition());
		return FReply::Handled();
	}

	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply ULxUITitleBarWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bIsDraggingTitleBar && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		EndTitleBarDrag();
		return FReply::Handled().ReleaseMouseCapture();
	}

	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

void ULxUITitleBarWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	EndTitleBarDrag();
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

void ULxUITitleBarWidget::NativeDestruct()
{
	if (WindowCloseButton) WindowCloseButton->OnClicked.RemoveDynamic(this, &ULxUITitleBarWidget::HandleWindowCloseButtonClicked);
	EndTitleBarDrag();
	Super::NativeDestruct();
}

void ULxUITitleBarWidget::EndTitleBarDrag()
{
	if (ULxUIBaseObject* DragTarget = DragTargetUIObject.Get(); bIsDraggingTitleBar && DragTarget)
	{
		DragTarget->EndUIDrag();
	}

	bIsDraggingTitleBar = false;
	DragTargetUIObject.Reset();
}
