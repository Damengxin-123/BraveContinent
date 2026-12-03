#include "LxRestWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxPlayerSettingsSubsystem.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRestComponent.h"

void ULxRestWidget::NativeConstruct()
{
	Super::NativeConstruct();
	AccelerationButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleAcceleration);
	RegisterInputActionReceive(ELxInputActionID::InteractionInteract);
	if (auto* Settings = GetGameInstance()->GetSubsystem<ULxPlayerSettingsSubsystem>())
		Settings->OnInputSettingsChanged.AddUObject(this, &ThisClass::RefreshRestStatus);
	RefreshRestStatus();
}

void ULxRestWidget::NativeDestruct()
{
	if (auto* Game = GetGameInstance())
		if (auto* Settings = Game->GetSubsystem<ULxPlayerSettingsSubsystem>())
			Settings->OnInputSettingsChanged.RemoveAll(this);
	AccelerationButton->OnClicked.RemoveAll(this);
	Super::NativeDestruct();
}

bool ULxRestWidget::HandleInputEvent(ELxInputActionID InputID, const FLxInputValue& Value)
{
	if (InputID != ELxInputActionID::InteractionInteract || !Value.m_blValue || !RestComponent.IsValid())
		return false;
	ToggleAcceleration();
	return true;
}

void ULxRestWidget::ToggleAcceleration()
{
	if (auto* Rest = RestComponent.Get()) Rest->ToggleTimeAcceleration();
}

void ULxRestWidget::RefreshRestStatus()
{
	if (!AccelerationLabel) return;
	const auto* Rest = RestComponent.Get();
	const bool bAccelerated = Rest && Rest->IsTimeAccelerated();
	const auto* Settings = GetGameInstance()->GetSubsystem<ULxPlayerSettingsSubsystem>();
	const auto* InputInfo = LxInputActionConfig::GetInputActionInfo(ELxInputActionID::InteractionInteract);
	const FKey Key = Settings ? Settings->GetEffectiveKey(ELxInputActionID::InteractionInteract)
		: InputInfo ? InputInfo->DefaultKey : FKey();
	const FText Label = bAccelerated
		? NSLOCTEXT("LxRest", "StopAcceleration", "停止时间加速")
		: NSLOCTEXT("LxRest", "StartAcceleration", "加速时间至 500%");
	AccelerationLabel->SetText(Key.IsValid()
		? FText::Format(NSLOCTEXT("LxRest", "AccelerationWithKey", "[{0}]  {1}"), Key.GetDisplayName(), Label)
		: Label);
	OnRestStatusChanged(bAccelerated);
}
