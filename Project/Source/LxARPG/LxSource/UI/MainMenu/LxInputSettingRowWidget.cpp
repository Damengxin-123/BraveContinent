#include "LxInputSettingRowWidget.h"

#include "LxSettingsWidget.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"

void ULxInputSettingRowWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshInputRow();
}

void ULxInputSettingRowWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (!IsDesignTime()) RefreshInputRow();
}

void ULxInputSettingRowWidget::InitializeInputRow(ULxSettingsWidget* InSettings, ELxInputActionID InActionID)
{
	Settings = InSettings;
	InputActionID = InActionID;
	RefreshInputRow();
}

void ULxInputSettingRowWidget::RefreshInputRow()
{
	if (IsDesignTime()) return;
	ReceiveInputRowChanged();
	RefreshBoundText(TEXT("操作名称"), GetActionDisplayName());
	RefreshBoundText(TEXT("默认按键"), GetDefaultKeyText());
	RefreshBoundText(TEXT("修改按键文字"), GetCurrentKeyText());
	if (auto* Highlight = Cast<UBorder>(GetWidgetFromName(TEXT("按键捕获高亮"))))
		Highlight->SetVisibility(IsCapturingThisRow() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void ULxInputSettingRowWidget::RefreshBoundText(FName WidgetName, const FText& Text)
{
	if (auto* TextWidget = Cast<UTextBlock>(GetWidgetFromName(WidgetName)))
	{
		// SetText 会解除文字绑定；刷新后恢复原委托，旧蓝图绑定仍可继续驱动显示。
		const FGetText ExistingBinding = TextWidget->TextDelegate;
		TextWidget->SetText(Text);
		if (ExistingBinding.IsBound())
		{
			TextWidget->TextDelegate = ExistingBinding;
			TextWidget->SynchronizeProperties();
		}
	}
}

FText ULxInputSettingRowWidget::GetActionDisplayName() const
{
	if (const FLxInputActionInfo* Info = LxInputActionConfig::GetInputActionInfo(InputActionID))
	{
		if (!Info->DisplayName.IsEmpty()) return Info->DisplayName;
	}
	const UEnum* Enum = StaticEnum<ELxInputActionID>();
	return Enum ? Enum->GetDisplayNameTextByValue(static_cast<int64>(InputActionID)) : FText::GetEmpty();
}

FText ULxInputSettingRowWidget::GetDefaultKeyText() const
{
	const FLxInputActionInfo* Info = LxInputActionConfig::GetInputActionInfo(InputActionID);
	return Info ? Info->DefaultKey.GetDisplayName() : FText::GetEmpty();
}

FText ULxInputSettingRowWidget::GetCurrentKeyText() const
{
	if (IsCapturingThisRow()) return NSLOCTEXT("LxSettings", "InputRowCapturingKey", "请按键…");
	if (const ULxSettingsWidget* Owner = Settings.Get())
	{
		return Owner->GetPendingInputKey(InputActionID).GetDisplayName();
	}
	return GetDefaultKeyText();
}

bool ULxInputSettingRowWidget::IsCapturingThisRow() const
{
	const ULxSettingsWidget* Owner = Settings.Get();
	return Owner && InputActionID != ELxInputActionID::None && Owner->IsCapturingInputAction(InputActionID);
}

void ULxInputSettingRowWidget::RequestKeyCapture()
{
	if (ULxSettingsWidget* Owner = Settings.Get()) Owner->BeginInputKeyCapture(InputActionID);
}
