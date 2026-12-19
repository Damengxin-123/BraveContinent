#include "LxSettingsWidget.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"


#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/PlatformProperties.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LxInputSettingRowWidget.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMenuPreferences.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxPlayerSettingsSubsystem.h"

namespace
{
	/** 覆盖数组按操作比较，不受存档条目顺序影响。 */
	bool AreInputSettingsEqual(const TArray<FLxInputKeySetting>& A, const TArray<FLxInputKeySetting>& B)
	{
		if (A.Num() != B.Num()) return false;
		for (const FLxInputKeySetting& Entry : A)
		{
			if (!B.ContainsByPredicate([&Entry](const FLxInputKeySetting& Other)
			{
				return Entry.InputActionID == Other.InputActionID && Entry.LocalSettingKey == Other.LocalSettingKey;
			})) return false;
		}
		return true;
	}
}

void ULxSettingsWidget::OpenLANPanel()
{
    if (auto* LAN = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr) LAN->OpenPanel(GetOwningPlayer());
}

void ULxSettingsWidget::NativeConstruct()
{
	bBlockSceneMouseInput = true;
	if (!IsDesignTime() && !bEditing)
	{
		OriginalSettings = ReadCurrentSettings();
		PendingSettings = OriginalSettings;
		ReadCurrentInputSettings();
		bEditing = true;
	}

	SetIsFocusable(true);
	Super::NativeConstruct();
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("帧率开关")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleShowFrameRate);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("局域网联机")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenLANPanel);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("声音设置")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenAudioSettingsPage);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("显示设置")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenDisplaySettingsPage);
	if (auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("分辨率选项"))))
		Combo->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::HandleResolutionSelected);
	if (auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("DLSS超分辨率选项"))))
	{
		Combo->ClearOptions();
		Combo->AddOption(TEXT("关闭（TSR）"));
		const bool bAvailable = !IsDesignTime() && ULxMenuPreferences::IsDLSSAvailable();
		if (bAvailable)
		{
			Combo->AddOption(TEXT("DLSS 质量"));
			Combo->AddOption(TEXT("DLSS 平衡"));
			Combo->AddOption(TEXT("DLSS 性能"));
		}
		Combo->SetIsEnabled(bAvailable);
		Combo->SetToolTipText(bAvailable
			? NSLOCTEXT("LxSettings", "DLSSDescription", "使用 NVIDIA DLSS 超分辨率，点击应用后生效")
			: NSLOCTEXT("LxSettings", "DLSSUnavailable", "当前显卡、驱动或渲染环境不支持 DLSS 超分辨率"));
		Combo->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::HandleDLSSSelected);
	}
	if (auto* Slider = Cast<USlider>(GetWidgetFromName(TEXT("环境音量滑条"))))
		Slider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::SetAmbientVolume);
	if (auto* Slider = Cast<USlider>(GetWidgetFromName(TEXT("技能音量滑条"))))
		Slider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::SetSkillVolume);
	if (auto* Slider = Cast<USlider>(GetWidgetFromName(TEXT("背景音乐音量滑条"))))
		Slider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::SetMusicVolume);
	if (!IsDesignTime())
	{
		RefreshResolutionOptions();
		NotifySettingsChanged();
		RefreshInputRows();
		ReceiveSettingsPageChanged();
		RefreshSettingsPresentation();
		FocusSettings();
	}
}

void ULxSettingsWidget::CloseUIDisplay()
{
	EndUIDrag();
	CancelSettings();
}

void ULxSettingsWidget::RefreshSettingsPresentation()
{
	if (auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("DLSS超分辨率选项"))))
	{
		const int32 Index = FMath::Clamp(static_cast<int32>(PendingSettings.DLSSPreset), 0, FMath::Max(0, Combo->GetOptionCount() - 1));
		if (Combo->GetSelectedIndex() != Index) Combo->SetSelectedIndex(Index);
	}
	if (auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("分辨率选项"))))
	{
		const int32 Index = ResolutionOptions.IndexOfByKey(PendingSettings.ScreenResolution);
		if (Index != INDEX_NONE && Combo->GetSelectedIndex() != Index)
		{
			Combo->SetSelectedIndex(Index);
		}
	}

	// 同步蓝图布局中的数值、进度条及分类音量滑条。
	const auto SetText = [this](const TCHAR* Name, const FText& Value)
	{
		if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(Name))) Text->SetText(Value);
	};
	const auto VolumeText = [](float Volume)
	{
		return FText::Format(NSLOCTEXT("LxSettings", "WindowMasterVolume", "{0}%"), FText::AsNumber(FMath::RoundToInt(Volume * 100.00f)));
	};
	SetText(TEXT("音量数值"), VolumeText(PendingSettings.MasterVolume));
	const auto RefreshVolume = [this, &SetText, &VolumeText](const TCHAR* SliderName, const TCHAR* LabelName, const TCHAR* ProgressName, float Volume)
	{
		if (auto* Slider = Cast<USlider>(GetWidgetFromName(SliderName))) Slider->SetValue(Volume);
		if (auto* Progress = Cast<UProgressBar>(GetWidgetFromName(ProgressName))) Progress->SetPercent(Volume);
		SetText(LabelName, VolumeText(Volume));
	};
	RefreshVolume(TEXT("环境音量滑条"), TEXT("环境音量数值"), TEXT("环境音量进度"), PendingSettings.AmbientVolume);
	RefreshVolume(TEXT("技能音量滑条"), TEXT("技能音量数值"), TEXT("技能音量进度"), PendingSettings.SkillVolume);
	RefreshVolume(TEXT("背景音乐音量滑条"), TEXT("背景音乐音量数值"), TEXT("背景音乐音量进度"), PendingSettings.MusicVolume);
	FNumberFormattingOptions SensitivityFormat;
	SensitivityFormat.SetUseGrouping(false).SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2);
	SetText(TEXT("灵敏度数值"), FText::AsNumber(PendingSettings.LookSensitivity, &SensitivityFormat));
	if (auto* Progress = Cast<UProgressBar>(GetWidgetFromName(TEXT("主音量进度"))))
		Progress->SetPercent(PendingSettings.MasterVolume);
	if (auto* Progress = Cast<UProgressBar>(GetWidgetFromName(TEXT("灵敏度进度"))))
		Progress->SetPercent(FMath::Clamp((PendingSettings.LookSensitivity - 0.1f) / 2.9f, 0.f, 1.f));
	const FText Enabled = NSLOCTEXT("LxSettings", "WindowOptionEnabled", "开启");
	const FText Disabled = NSLOCTEXT("LxSettings", "WindowOptionDisabled", "关闭");
	SetText(TEXT("帧率状态"), PendingSettings.bShowFrameRate ? Enabled : Disabled);
	if (auto* Marker = GetWidgetFromName(TEXT("帧率状态勾选标记")))
		Marker->SetVisibility(PendingSettings.bShowFrameRate ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	SetText(TEXT("同步状态"), PendingSettings.bVSyncEnabled ? Enabled : Disabled);
	SetText(TEXT("反转状态"), PendingSettings.bInvertLookY ? Enabled : Disabled);
	// 白色勾线由蓝图布局提供，只按真实草稿切换可见性。
	if (auto* Marker = GetWidgetFromName(TEXT("同步状态勾选标记")))
		Marker->SetVisibility(PendingSettings.bVSyncEnabled ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Marker = GetWidgetFromName(TEXT("反转状态勾选标记")))
		Marker->SetVisibility(PendingSettings.bInvertLookY ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Marker = GetWidgetFromName(TEXT("常规分页选中")))
		Marker->SetVisibility(SettingsPageIndex == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Marker = GetWidgetFromName(TEXT("输入分页选中")))
		Marker->SetVisibility(SettingsPageIndex == 1 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Marker = GetWidgetFromName(TEXT("声音分页选中")))
		Marker->SetVisibility(SettingsPageIndex == 2 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Marker = GetWidgetFromName(TEXT("显示分页选中")))
		Marker->SetVisibility(SettingsPageIndex == 3 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	SetText(TEXT("设置页脚提示"), IsCapturingInputKey() ? GetInputStatusText() : HasPendingChanges()
		? NSLOCTEXT("LxSettings", "WindowChangesPending", "设置修改尚未应用")
		: NSLOCTEXT("LxSettings", "WindowChangesApplyHint", "修改将在应用后生效"));
}

void ULxSettingsWidget::FocusSettings()
{
	if (!IsDesignTime() && GetOwningLocalPlayer() && GetCachedWidget().IsValid()) SetKeyboardFocus();
}

void ULxSettingsWidget::NativeDestruct()
{
	RestoreInputListWheelPolicy();
	CapturingInputAction = ELxInputActionID::None;
	InputRows.Reset();
	InputSettingsList = nullptr;
	Super::NativeDestruct();
}

void ULxSettingsWidget::BeginEditing()
{
	// 每次重新打开回到宿主居中的初始位置，保留原有旋转、缩放与倾斜配置。
	SetRenderTranslation(FVector2D::ZeroVector);
	ReloadSettings();
	FocusSettings();
}

void ULxSettingsWidget::ReloadSettings()
{
	RestoreInputListWheelPolicy();
	OriginalSettings = ReadCurrentSettings();
	PendingSettings = OriginalSettings;
	InputStatusText = FText::GetEmpty();
	ReadCurrentInputSettings();
	CapturingInputAction = ELxInputActionID::None;
	PendingModifierKey = FKey();
	SettingsPageIndex = 0;
	bEditing = true;
	RefreshResolutionOptions();
	NotifySettingsChanged();
	RefreshInputRows();
	ReceiveSettingsPageChanged();
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::RefreshResolutionOptions()
{
	ResolutionOptions.Reset();
	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	const FIntPoint DesktopResolution = Settings ? Settings->GetDesktopResolution() : FIntPoint::ZeroValue;
	if (Settings && !FPlatformProperties::HasFixedResolution())
	{
		if (Settings->GetFullscreenMode() == EWindowMode::Fullscreen)
		{
			UKismetSystemLibrary::GetSupportedFullscreenResolutions(ResolutionOptions);
		}
		else
		{
			UKismetSystemLibrary::GetConvenientWindowedResolutions(ResolutionOptions);
			if (DesktopResolution.X > 0 && DesktopResolution.Y > 0)
			{
				ResolutionOptions.Add(FIntPoint::ZeroValue);
			}
		}
	}

	if (OriginalSettings.ScreenResolution.X >= 0 && OriginalSettings.ScreenResolution.Y >= 0)
	{
		ResolutionOptions.AddUnique(OriginalSettings.ScreenResolution);
	}
	if (PendingSettings.ScreenResolution.X >= 0 && PendingSettings.ScreenResolution.Y >= 0)
	{
		ResolutionOptions.AddUnique(PendingSettings.ScreenResolution);
	}
	// 引擎枚举可能返回重复的显示模式，下拉框只显示一次对应的宽高。
	ResolutionOptions.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X == B.X ? A.Y < B.Y : A.X < B.X;
	});
	for (int32 Index = ResolutionOptions.Num() - 1; Index > 0; --Index)
	{
		if (ResolutionOptions[Index] == ResolutionOptions[Index - 1])
		{
			ResolutionOptions.RemoveAt(Index);
		}
	}

	if (auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("分辨率选项"))))
	{
		Combo->ClearOptions();
		for (const FIntPoint& Resolution : ResolutionOptions)
		{
			if (Resolution == FIntPoint::ZeroValue)
			{
				Combo->AddOption(FText::Format(
					NSLOCTEXT("LxSettings", "DesktopResolution", "桌面分辨率（{0}）"),
					FText::FromString(FString::Printf(TEXT("%d × %d"), DesktopResolution.X, DesktopResolution.Y))).ToString());
			}
			else
			{
				Combo->AddOption(FString::Printf(TEXT("%d × %d"), Resolution.X, Resolution.Y));
			}
		}
		Combo->SetIsEnabled(ResolutionOptions.Num() > 1);
		Combo->SetToolTipText(ResolutionOptions.Contains(FIntPoint::ZeroValue)
			? NSLOCTEXT("LxSettings", "BorderlessResolutionHint", "桌面分辨率使用无边框全屏，其他分辨率使用窗口模式。")
			: FText::GetEmpty());
	}
}

void ULxSettingsWidget::HandleResolutionSelected(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (SelectionType == ESelectInfo::Direct) return;
	if (const auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("分辨率选项"))))
	{
		const int32 Index = Combo->FindOptionIndex(SelectedItem);
		if (ResolutionOptions.IsValidIndex(Index)) SetScreenResolution(ResolutionOptions[Index]);
	}
}

void ULxSettingsWidget::SetScreenResolution(FIntPoint Resolution)
{
	if (!bEditing) BeginEditing();
	if (PendingSettings.ScreenResolution == Resolution || !ResolutionOptions.Contains(Resolution)) return;
	PendingSettings.ScreenResolution = Resolution;
	NotifySettingsChanged();
}

void ULxSettingsWidget::HandleDLSSSelected(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (SelectionType == ESelectInfo::Direct || !bEditing || !ULxMenuPreferences::IsDLSSAvailable()) return;
	const auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("DLSS超分辨率选项")));
	const int32 Index = Combo ? Combo->FindOptionIndex(SelectedItem) : INDEX_NONE;
	if (Index < 0 || Index > static_cast<int32>(ELxDLSSPreset::Performance)) return;
	PendingSettings.DLSSPreset = static_cast<ELxDLSSPreset>(Index);
	NotifySettingsChanged();
}

void ULxSettingsWidget::SetQualityLevel(int32 QualityLevel)
{
	const int32 ClampedValue = FMath::Clamp(QualityLevel, -1, 4);
	if (PendingSettings.QualityLevel == ClampedValue) return;
	if (!bEditing) BeginEditing();
	if (PendingSettings.QualityLevel == ClampedValue) return;
	PendingSettings.QualityLevel = ClampedValue;
	NotifySettingsChanged();
}

void ULxSettingsWidget::SetVSyncEnabled(bool bEnabled)
{
	if (PendingSettings.bVSyncEnabled == bEnabled) return;
	if (!bEditing) BeginEditing();
	if (PendingSettings.bVSyncEnabled == bEnabled) return;
	PendingSettings.bVSyncEnabled = bEnabled;
	NotifySettingsChanged();
}

void ULxSettingsWidget::SetShowFrameRate(bool bEnabled)
{
	if (!bEditing) BeginEditing();
	if (PendingSettings.bShowFrameRate == bEnabled) return;
	PendingSettings.bShowFrameRate = bEnabled;
	NotifySettingsChanged();
}

void ULxSettingsWidget::ToggleShowFrameRate()
{
	if (!bEditing) BeginEditing();
	SetShowFrameRate(!PendingSettings.bShowFrameRate);
}

void ULxSettingsWidget::SetMasterVolume(float Volume)
{
	const float ClampedValue = FMath::IsFinite(Volume) ? FMath::Clamp(Volume, 0.f, 1.f) : 1.f;
	if (PendingSettings.MasterVolume == ClampedValue) return;
	if (!bEditing) BeginEditing();
	if (PendingSettings.MasterVolume == ClampedValue) return;
	PendingSettings.MasterVolume = ClampedValue;
	NotifySettingsChanged();
}

void ULxSettingsWidget::SetAmbientVolume(float Volume)
{
	SetCategoryVolume(&FLxMenuSettingsValues::AmbientVolume, Volume);
}

void ULxSettingsWidget::SetSkillVolume(float Volume)
{
	SetCategoryVolume(&FLxMenuSettingsValues::SkillVolume, Volume);
}

void ULxSettingsWidget::SetMusicVolume(float Volume)
{
	SetCategoryVolume(&FLxMenuSettingsValues::MusicVolume, Volume);
}

void ULxSettingsWidget::SetCategoryVolume(float FLxMenuSettingsValues::*Field, float Volume)
{
	if (!bEditing) BeginEditing();
	const float Clamped = ULxMenuPreferences::ClampVolume(Volume);
	if (PendingSettings.*Field == Clamped) return;
	PendingSettings.*Field = Clamped;
	NotifySettingsChanged();
}

void ULxSettingsWidget::SetLookSensitivity(float Sensitivity)
{
	const float ClampedValue = FMath::IsFinite(Sensitivity) ? FMath::Clamp(Sensitivity, 0.1f, 3.f) : 1.f;
	if (PendingSettings.LookSensitivity == ClampedValue) return;
	if (!bEditing) BeginEditing();
	if (PendingSettings.LookSensitivity == ClampedValue) return;
	PendingSettings.LookSensitivity = ClampedValue;
	NotifySettingsChanged();
}

void ULxSettingsWidget::SetInvertLookY(bool bInvert)
{
	if (PendingSettings.bInvertLookY == bInvert) return;
	if (!bEditing) BeginEditing();
	if (PendingSettings.bInvertLookY == bInvert) return;
	PendingSettings.bInvertLookY = bInvert;
	NotifySettingsChanged();
}

bool ULxSettingsWidget::ApplySettings()
{
	if (IsDesignTime()) return false;
	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!Settings) return false;
	if (!bEditing) BeginEditing();
	CancelInputKeyCapture();
	if (!AreInputSettingsEqual(PendingInputSettings, OriginalInputSettings))
	{
		ULxPlayerSettingsSubsystem* PlayerSettings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxPlayerSettingsSubsystem>() : nullptr;
		FText Error;
		if (!PlayerSettings || !PlayerSettings->SaveInputSettings(PendingInputSettings, Error))
		{
			SetInputStatus(Error.IsEmpty() ? NSLOCTEXT("LxSettings", "InputSaveUnavailable", "无法保存玩家按键配置，请重试。") : Error);
			OpenInputSettingsPage();
			return false;
		}
	}

	if (PendingSettings.QualityLevel >= 0)
	{
		Settings->SetOverallScalabilityLevel(FMath::Clamp(PendingSettings.QualityLevel, 0, 4));
	}
	Settings->SetVSyncEnabled(PendingSettings.bVSyncEnabled);
	if (PendingSettings.ScreenResolution != OriginalSettings.ScreenResolution)
	{
		FIntPoint Resolution = PendingSettings.ScreenResolution;
		if (Resolution == FIntPoint::ZeroValue)
		{
			Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
			Resolution = Settings->GetDesktopResolution();
		}
		else if (Settings->GetFullscreenMode() == EWindowMode::WindowedFullscreen)
		{
			// 无边框全屏使用桌面尺寸，自定义尺寸需要切换为窗口模式。
			Settings->SetFullscreenMode(EWindowMode::Windowed);
		}
		Settings->SetScreenResolution(Resolution);
		// 编辑器预览只保存选择，避免调整编辑器视口或桌面显示模式。
		if (!GIsEditor) Settings->ApplyResolutionSettings(false);
		Settings->ConfirmVideoMode();
	}
	Settings->ApplyNonResolutionSettings();
	Settings->SaveSettings();

	ULxMenuPreferences* Preferences = GetMutableDefault<ULxMenuPreferences>();
	Preferences->DLSSPreset = PendingSettings.DLSSPreset;
	Preferences->bShowFrameRate = PendingSettings.bShowFrameRate;
	Preferences->MasterVolume = PendingSettings.MasterVolume;
	Preferences->AmbientVolume = PendingSettings.AmbientVolume;
	Preferences->SkillVolume = PendingSettings.SkillVolume;
	Preferences->MusicVolume = PendingSettings.MusicVolume;
	Preferences->LookSensitivity = PendingSettings.LookSensitivity;
	Preferences->bInvertLookY = PendingSettings.bInvertLookY;
	Preferences->Apply(GetWorld());
	Preferences->SaveConfig();

	OriginalSettings = ReadCurrentSettings();
	PendingSettings = OriginalSettings;
	ReadCurrentInputSettings();
	bEditing = false;
	NotifySettingsChanged();
	ReceiveSettingsApplied();
	RequestClose(true);
	return true;
}

void ULxSettingsWidget::CancelSettings()
{
	RestoreInputListWheelPolicy();
	PendingSettings = OriginalSettings;
	PendingInputSettings = OriginalInputSettings;
	CapturingInputAction = ELxInputActionID::None;
	InputStatusText = FText::GetEmpty();
	bEditing = false;
	NotifySettingsChanged();
	RefreshInputRows();
	ReceiveSettingsCanceled();
	RequestClose(false);
}

bool ULxSettingsWidget::HasPendingChanges() const
{
	return bEditing && (PendingSettings.QualityLevel != OriginalSettings.QualityLevel
		|| PendingSettings.DLSSPreset != OriginalSettings.DLSSPreset
		|| PendingSettings.ScreenResolution != OriginalSettings.ScreenResolution
		|| PendingSettings.bShowFrameRate != OriginalSettings.bShowFrameRate
		|| PendingSettings.bVSyncEnabled != OriginalSettings.bVSyncEnabled
		|| PendingSettings.MasterVolume != OriginalSettings.MasterVolume
		|| PendingSettings.AmbientVolume != OriginalSettings.AmbientVolume
		|| PendingSettings.SkillVolume != OriginalSettings.SkillVolume
		|| PendingSettings.MusicVolume != OriginalSettings.MusicVolume
		|| PendingSettings.LookSensitivity != OriginalSettings.LookSensitivity
		|| PendingSettings.bInvertLookY != OriginalSettings.bInvertLookY
		|| !AreInputSettingsEqual(PendingInputSettings, OriginalInputSettings));
}

bool ULxSettingsWidget::IsSettingsAvailable() const
{
	return !IsDesignTime() && GEngine && GEngine->GetGameUserSettings();
}

FText ULxSettingsWidget::GetQualityDisplayName() const
{
	switch (PendingSettings.QualityLevel)
	{
	case 0: return NSLOCTEXT("LxSettings", "QualityLow", "低");
	case 1: return NSLOCTEXT("LxSettings", "QualityMedium", "中");
	case 2: return NSLOCTEXT("LxSettings", "QualityHigh", "高");
	case 3: return NSLOCTEXT("LxSettings", "QualityEpic", "极高");
	case 4: return NSLOCTEXT("LxSettings", "QualityCinematic", "影视级");
	default: return NSLOCTEXT("LxSettings", "QualityCustom", "自定义");
	}
}

FLxMenuSettingsValues ULxSettingsWidget::ReadCurrentSettings() const
{
	FLxMenuSettingsValues Values;
	if (!IsDesignTime())
	{
		if (const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		{
			Values.QualityLevel = FMath::Clamp(Settings->GetOverallScalabilityLevel(), -1, 4);
			Values.bVSyncEnabled = Settings->IsVSyncEnabled();
			Values.ScreenResolution = Settings->GetFullscreenMode() == EWindowMode::WindowedFullscreen
				? FIntPoint::ZeroValue : Settings->GetScreenResolution();
		}
	}

	const ULxMenuPreferences* Preferences = GetDefault<ULxMenuPreferences>();
	Values.DLSSPreset = IsDesignTime() || ULxMenuPreferences::IsDLSSAvailable() ? Preferences->DLSSPreset : ELxDLSSPreset::Off;
	Values.MasterVolume = ULxMenuPreferences::ClampVolume(Preferences->MasterVolume);
	Values.AmbientVolume = ULxMenuPreferences::ClampVolume(Preferences->AmbientVolume);
	Values.SkillVolume = ULxMenuPreferences::ClampVolume(Preferences->SkillVolume);
	Values.MusicVolume = ULxMenuPreferences::ClampVolume(Preferences->MusicVolume);
	Values.LookSensitivity = FMath::IsFinite(Preferences->LookSensitivity) ? FMath::Clamp(Preferences->LookSensitivity, 0.1f, 3.f) : 1.f;
	Values.bShowFrameRate = Preferences->bShowFrameRate;
	Values.bInvertLookY = Preferences->bInvertLookY;
	return Values;
}

void ULxSettingsWidget::NotifySettingsChanged()
{
	if (!IsDesignTime()) ReceiveSettingsChanged(PendingSettings, HasPendingChanges());
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::RequestClose(bool bApplied)
{
	if (IsDesignTime()) return;
	ReceiveCloseRequested(bApplied);
	OnCloseRequested.Broadcast(bApplied);
}

void ULxSettingsWidget::ReadCurrentInputSettings()
{
	OriginalInputSettings.Reset();
	if (ULxPlayerSettingsSubsystem* Settings = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxPlayerSettingsSubsystem>() : nullptr)
	{
		Settings->EnsureLoaded();
		OriginalInputSettings = Settings->GetKeyOverrides();
		OriginalInputSettings.RemoveAll([](const FLxInputKeySetting& Entry)
		{
			return !LxInputActionConfig::IsUserRemappableAction(Entry.InputActionID);
		});
		InputStatusText = Settings->GetLastError();
	}
	PendingInputSettings = OriginalInputSettings;
}

void ULxSettingsWidget::RegisterInputSettingsList(UPanelWidget* List)
{
	if (InputSettingsList != List)
	{
		CancelInputKeyCapture();
		InputRows.Reset();
		InputSettingsList = List;
		if (InputSettingsList) InputSettingsList->ClearChildren();
	}
	RefreshInputRows();
}

FKey ULxSettingsWidget::GetPendingInputKey(ELxInputActionID ActionID) const
{
	if (LxInputActionConfig::IsUserRemappableAction(ActionID))
	{
		for (const FLxInputKeySetting& Entry : PendingInputSettings)
		{
			if (Entry.InputActionID == ActionID) return Entry.LocalSettingKey;
		}
	}
	const FLxInputActionInfo* Info = LxInputActionConfig::GetInputActionInfo(ActionID);
	return Info ? Info->DefaultKey : FKey();
}

bool ULxSettingsWidget::SetPendingInputKey(ELxInputActionID ActionID, FKey Key)
{
	if (!LxInputActionConfig::IsUserRemappableAction(ActionID) || !LxInputActionConfig::IsSupportedUserKey(Key))
	{
		SetInputStatus(NSLOCTEXT("LxSettings", "UnsupportedInputKey", "此操作或按键不支持修改，请选择键盘按键、鼠标按钮或单方向滚轮。"));
		return false;
	}
	if (GetPendingInputKey(ActionID) == Key) return true;
	if (!bEditing) BeginEditing();
	const FLxInputActionInfo* Target = LxInputActionConfig::GetInputActionInfo(ActionID);
	for (const TPair<ELxInputActionID, FLxInputActionInfo>& Pair : LxInputActionConfig::GetInputActionInfoMap())
	{
		if (Pair.Key == ActionID || GetPendingInputKey(Pair.Key) != Key) continue;
		// 配置表原本共键的上下文操作允许继续共键；其余用户新建的同键冲突拒绝。
		if (Target && Target->DefaultKey == Pair.Value.DefaultKey) continue;
		const UEnum* Enum = StaticEnum<ELxInputActionID>();
		const FText Name = !Pair.Value.DisplayName.IsEmpty() ? Pair.Value.DisplayName
			: Enum->GetDisplayNameTextByValue(static_cast<int64>(Pair.Key));
		SetInputStatus(FText::Format(NSLOCTEXT("LxSettings", "InputKeyConflict", "按键“{0}”已用于“{1}”，请先修改该操作的按键。"), Key.GetDisplayName(), Name));
		return false;
	}
	PendingInputSettings.RemoveAll([ActionID](const FLxInputKeySetting& Entry) { return Entry.InputActionID == ActionID; });
	if (Target && Key != Target->DefaultKey)
	{
		FLxInputKeySetting& Entry = PendingInputSettings.AddDefaulted_GetRef();
		Entry.InputActionID = ActionID;
		Entry.LocalSettingKey = Key;
	}
	PendingInputSettings.Sort([](const FLxInputKeySetting& A, const FLxInputKeySetting& B)
	{
		return static_cast<uint8>(A.InputActionID) < static_cast<uint8>(B.InputActionID);
	});
	SetInputStatus(NSLOCTEXT("LxSettings", "InputDraftChanged", "按键已加入编辑草稿，点击应用后保存并生效。"));
	NotifySettingsChanged();
	RefreshInputRows();
	return true;
}

void ULxSettingsWidget::BeginInputKeyCapture(ELxInputActionID ActionID)
{
	if (!LxInputActionConfig::IsUserRemappableAction(ActionID)) return;
	if (!bEditing) BeginEditing();
	CapturingInputAction = ActionID;
	PendingModifierKey = FKey();
	if (UScrollBox* Scroll = Cast<UScrollBox>(InputSettingsList); Scroll && !InputListWheelPolicy.IsSet())
	{
		InputListWheelPolicy = static_cast<uint8>(Scroll->GetConsumeMouseWheel());
		Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::Never);
	}
	const FLxInputActionInfo* Info = LxInputActionConfig::GetInputActionInfo(ActionID);
	const FText Name = Info && !Info->DisplayName.IsEmpty() ? Info->DisplayName
		: StaticEnum<ELxInputActionID>()->GetDisplayNameTextByValue(static_cast<int64>(ActionID));
	SetInputStatus(FText::Format(NSLOCTEXT("LxSettings", "InputCapturePrompt", "正在修改“{0}”：请按键盘按键、鼠标按钮或单方向滚轮，按 Esc 取消。"), Name));
	FocusSettings();
	RefreshInputRows();
}

void ULxSettingsWidget::CancelInputKeyCapture()
{
	if (!IsCapturingInputKey()) return;
	RestoreInputListWheelPolicy();
	CapturingInputAction = ELxInputActionID::None;
	PendingModifierKey = FKey();
	SetInputStatus(NSLOCTEXT("LxSettings", "InputCaptureCanceled", "已取消本次改键。"));
	RefreshInputRows();
}

void ULxSettingsWidget::RestoreDefaultInputSettings()
{
	if (!bEditing) BeginEditing();
	RestoreInputListWheelPolicy();
	CapturingInputAction = ELxInputActionID::None;
	PendingInputSettings.Reset();
	SetInputStatus(NSLOCTEXT("LxSettings", "InputDefaultsPending", "已恢复预设按键，点击应用后保存并生效。"));
	NotifySettingsChanged();
	RefreshInputRows();
}

void ULxSettingsWidget::OpenGeneralSettingsPage()
{
	CancelInputKeyCapture();
	SettingsPageIndex = 0;
	ReceiveSettingsPageChanged();
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::OpenInputSettingsPage()
{
	SettingsPageIndex = 1;
	RefreshInputRows();
	ReceiveSettingsPageChanged();
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::OpenAudioSettingsPage()
{
	CancelInputKeyCapture();
	SettingsPageIndex = 2;
	ReceiveSettingsPageChanged();
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::OpenDisplaySettingsPage()
{
	CancelInputKeyCapture();
	SettingsPageIndex = 3;
	ReceiveSettingsPageChanged();
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::RefreshInputRows()
{
	if (IsDesignTime()) return;
	TSubclassOf<ULxInputSettingRowWidget> RowClass = InputRowWidgetClass;
	// 兼容旧宿主蓝图保存的空嵌入模板，优先采用当前设置蓝图的类默认值。
	if (!RowClass)
	{
		if (const ULxSettingsWidget* Defaults = GetClass()->GetDefaultObject<ULxSettingsWidget>()) RowClass = Defaults->InputRowWidgetClass;
	}
	if (InputSettingsList && RowClass)
	{
		TArray<ELxInputActionID> Actions;
		for (const TPair<ELxInputActionID, FLxInputActionInfo>& Pair : LxInputActionConfig::GetInputActionInfoMap())
		{
			if (LxInputActionConfig::IsUserRemappableAction(Pair.Key)) Actions.Add(Pair.Key);
		}
		Actions.Sort([](ELxInputActionID A, ELxInputActionID B) { return static_cast<uint8>(A) < static_cast<uint8>(B); });
		bool bRebuild = Actions.Num() != InputRows.Num();
		for (int32 Index = 0; !bRebuild && Index < Actions.Num(); ++Index)
		{
			bRebuild = !InputRows[Index] || InputRows[Index]->GetInputActionID() != Actions[Index];
		}
		if (bRebuild)
		{
			InputSettingsList->ClearChildren();
			InputRows.Reset();
			for (ELxInputActionID ActionID : Actions)
			{
				// 使用当前控件作为拥有者，让编辑器预览与游戏实例共享同一蓝图创建流程。
				ULxInputSettingRowWidget* Row = CreateWidget<ULxInputSettingRowWidget>(this, RowClass);
				if (!Row) continue;
				Row->InitializeInputRow(this, ActionID);
				InputRows.Add(Row);
				InputSettingsList->AddChild(Row);
			}
		}
		for (ULxInputSettingRowWidget* Row : InputRows) if (Row) Row->RefreshInputRow();
	}
	ReceiveInputSettingsChanged();
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::SetInputStatus(const FText& Message)
{
	InputStatusText = Message;
	if (!IsDesignTime()) ReceiveInputSettingsChanged();
	RefreshSettingsPresentation();
}

void ULxSettingsWidget::CompleteInputKeyCapture(const FKey& Key, bool bHasModifiers)
{
	RestoreInputListWheelPolicy();
	const ELxInputActionID ActionID = CapturingInputAction;
	CapturingInputAction = ELxInputActionID::None;
	PendingModifierKey = FKey();
	if (bHasModifiers)
	{
		SetInputStatus(NSLOCTEXT("LxSettings", "InputChordUnsupported", "请只设置一个按键，不支持 Ctrl、Alt、Shift 等组合按键。"));
	}
	else if (GetPendingInputKey(ActionID) == Key)
	{
		// 确认原按键仍然结束捕获提示，但不新增覆盖项或修改任何设置草稿。
		SetInputStatus(NSLOCTEXT("LxSettings", "InputKeyUnchanged", "按键未更改"));
	}
	else SetPendingInputKey(ActionID, Key);
	RefreshInputRows();
}

FReply ULxSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (!IsCapturingInputKey()) return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
	if (KeyEvent.GetKey() == EKeys::Escape) CancelInputKeyCapture();
	else if (!KeyEvent.IsRepeat())
	{
		const FKey Key = KeyEvent.GetKey();
		if (Key.IsModifierKey())
		{
			if (PendingModifierKey.IsValid() && PendingModifierKey != Key) CompleteInputKeyCapture(Key, true);
			else PendingModifierKey = Key;
			return FReply::Handled();
		}
		const bool bChord = (KeyEvent.IsShiftDown() && Key != EKeys::LeftShift && Key != EKeys::RightShift)
			|| (KeyEvent.IsControlDown() && Key != EKeys::LeftControl && Key != EKeys::RightControl)
			|| (KeyEvent.IsAltDown() && Key != EKeys::LeftAlt && Key != EKeys::RightAlt)
			|| (KeyEvent.IsCommandDown() && Key != EKeys::LeftCommand && Key != EKeys::RightCommand);
		CompleteInputKeyCapture(Key, bChord);
	}
	return FReply::Handled();
}

FReply ULxSettingsWidget::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (!IsCapturingInputKey()) return Super::NativeOnKeyUp(Geometry, KeyEvent);
	if (PendingModifierKey.IsValid() && KeyEvent.GetKey() == PendingModifierKey)
	{
		const FKey ReleasedModifier = PendingModifierKey;
		CompleteInputKeyCapture(ReleasedModifier, KeyEvent.IsShiftDown() || KeyEvent.IsControlDown() || KeyEvent.IsAltDown() || KeyEvent.IsCommandDown());
	}
	return FReply::Handled();
}

FReply ULxSettingsWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (!IsCapturingInputKey()) return Super::NativeOnPreviewMouseButtonDown(Geometry, MouseEvent);
	CompleteInputKeyCapture(MouseEvent.GetEffectingButton(), MouseEvent.IsShiftDown() || MouseEvent.IsControlDown() || MouseEvent.IsAltDown() || MouseEvent.IsCommandDown());
	return FReply::Handled();
}

FReply ULxSettingsWidget::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (!IsCapturingInputKey()) return Super::NativeOnMouseWheel(Geometry, MouseEvent);
	if (!FMath::IsNearlyZero(MouseEvent.GetWheelDelta()))
	{
		CompleteInputKeyCapture(MouseEvent.GetWheelDelta() > 0.f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown,
			MouseEvent.IsShiftDown() || MouseEvent.IsControlDown() || MouseEvent.IsAltDown() || MouseEvent.IsCommandDown());
	}
	return FReply::Handled();
}

void ULxSettingsWidget::RestoreInputListWheelPolicy()
{
	if (!InputListWheelPolicy.IsSet()) return;
	if (UScrollBox* Scroll = Cast<UScrollBox>(InputSettingsList))
		Scroll->SetConsumeMouseWheel(static_cast<EConsumeMouseWheel>(InputListWheelPolicy.GetValue()));
	InputListWheelPolicy.Reset();
}
