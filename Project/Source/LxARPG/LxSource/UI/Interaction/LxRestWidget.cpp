#include "LxRestWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxPlayerSettingsSubsystem.h"

void ULxRestWidget::SetRestData(ULxCharacterDataTransactionComponent* Data)
{
	RestData = Data;
}

void ULxRestWidget::NativeConstruct()
{
	Super::NativeConstruct();
	AccelerationButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleAcceleration);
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
	if (InputID != ELxInputActionID::InteractionInteract || !Value.m_blValue || !RestData.IsValid())
		return false;
	ToggleAcceleration();
	return true;
}

void ULxRestWidget::ToggleAcceleration()
{
	if (auto* Rest = RestData.Get()) Rest->ToggleTimeAcceleration();
}

void ULxRestWidget::RefreshRestStatus()
{
	const auto* Rest = RestData.Get();
	bAccelerationSnapshot = Rest && Rest->IsTimeAccelerated();
	const auto* Settings = GetGameInstance()->GetSubsystem<ULxPlayerSettingsSubsystem>();
	const auto* InputInfo = LxInputActionConfig::GetInputActionInfo(ELxInputActionID::InteractionInteract);
	InteractionKeySnapshot = Settings ? Settings->GetEffectiveKey(ELxInputActionID::InteractionInteract)
		: InputInfo ? InputInfo->DefaultKey : FKey();
	RequestUIRefresh();
}

void ULxRestWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (!AccelerationLabel) return;
	const bool bAccelerated = bAccelerationSnapshot;
	const FKey& Key = InteractionKeySnapshot;
	const FText Label = bAccelerated
		? NSLOCTEXT("LxRest", "StopAcceleration", "停止时间加速")
		: NSLOCTEXT("LxRest", "StartAcceleration", "加速时间至 500%");
	AccelerationLabel->SetText(Key.IsValid()
		? FText::Format(NSLOCTEXT("LxRest", "AccelerationWithKey", "[{0}]  {1}"), Key.GetDisplayName(), Label)
		: Label);
	OnRestStatusChanged(bAccelerated);
}
