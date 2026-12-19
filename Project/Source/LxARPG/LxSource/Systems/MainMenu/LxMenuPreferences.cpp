#include "LxMenuPreferences.h"

#include "AudioDevice.h"
#include "Engine/World.h"
#if WITH_LX_DLSS
#include "DLSSLibrary.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#endif
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "UObject/ConstructorHelpers.h"

ULxMenuPreferences::ULxMenuPreferences()
{
	static const ConstructorHelpers::FObjectFinder<USoundMix> Mix(
		TEXT("/Game/项目内容/功能资产/音效/分类/音量混音.音量混音"));
	static const ConstructorHelpers::FObjectFinder<USoundClass> Environment(
		TEXT("/Game/项目内容/功能资产/音效/分类/环境音.环境音"));
	static const ConstructorHelpers::FObjectFinder<USoundClass> Skill(
		TEXT("/Game/项目内容/功能资产/音效/分类/技能音效.技能音效"));
	static const ConstructorHelpers::FObjectFinder<USoundClass> Music(
		TEXT("/Game/项目内容/功能资产/音效/分类/背景音乐.背景音乐"));
	VolumeMix = Mix.Object;
	AmbientSoundClass = Environment.Object;
	SkillSoundClass = Skill.Object;
	MusicSoundClass = Music.Object;
}

float ULxMenuPreferences::ClampVolume(float Value)
{
	return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.00f, 1.00f) : 1.00f;
}

void ULxMenuPreferences::Apply(UWorld* World)
{
	OnFrameRateDisplayChanged.Broadcast(bShowFrameRate);
	MasterVolume = ClampVolume(MasterVolume);
	AmbientVolume = ClampVolume(AmbientVolume);
	SkillVolume = ClampVolume(SkillVolume);
	MusicVolume = ClampVolume(MusicVolume);
	LookSensitivity = FMath::IsFinite(LookSensitivity) ? FMath::Clamp(LookSensitivity, 0.1f, 3.f) : 1.f;
	ApplyAudio(World);
	ApplyDLSS(World);
}

void ULxMenuPreferences::ApplyAudio(UWorld* World) const
{
	FAudioDevice* Device = World && World->GetNetMode() != NM_DedicatedServer ? World->GetAudioDeviceRaw() : nullptr;
	if (!Device) return;
	Device->SetTransientPrimaryVolume(ClampVolume(MasterVolume));
	if (!VolumeMix) return;

	Device->SetBaseSoundMix(VolumeMix);
	if (AmbientSoundClass)
		Device->SetSoundMixClassOverride(VolumeMix, AmbientSoundClass, ClampVolume(AmbientVolume), 1.00f, 0.10f, true);
	if (SkillSoundClass)
		Device->SetSoundMixClassOverride(VolumeMix, SkillSoundClass, ClampVolume(SkillVolume), 1.00f, 0.10f, true);
	if (MusicSoundClass)
		Device->SetSoundMixClassOverride(VolumeMix, MusicSoundClass, ClampVolume(MusicVolume), 1.00f, 0.10f, true);
}

bool ULxMenuPreferences::IsDLSSAvailable()
{
#if WITH_LX_DLSS
	return !IsRunningDedicatedServer() && UDLSSLibrary::IsDLSSSupported();
#else
	return false;
#endif
}

void ULxMenuPreferences::ApplyDLSS(UWorld* World) const
{
#if WITH_LX_DLSS
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || !IsDLSSAvailable()) return;
	auto* Percentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	if (!Percentage) return;
	static const FName ProfileTag(TEXT("LxDLSS"));
	const auto Disable = [Percentage]()
	{
		UDLSSLibrary::EnableDLSS(false);
		Percentage->Unset(ECVF_SetByTemp, ProfileTag);
	};
	UDLSSMode Mode;
	switch (DLSSPreset)
	{
	case ELxDLSSPreset::Quality: Mode = UDLSSMode::Quality; break;
	case ELxDLSSPreset::Balanced: Mode = UDLSSMode::Balanced; break;
	case ELxDLSSPreset::Performance: Mode = UDLSSMode::Performance; break;
	default: Disable(); return;
	}
	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	const FIntPoint Resolution = Settings ? Settings->GetScreenResolution() : FIntPoint::ZeroValue;
	float Optimal = 0.f, Minimum = 0.f, Maximum = 0.f, Sharpness = 0.f;
	bool Supported = false, Fixed = false;
	UDLSSLibrary::GetDLSSModeInformation(Mode, FVector2D(Resolution.X, Resolution.Y), Supported, Optimal, Fixed, Minimum, Maximum, Sharpness);
	if (!Supported || !FMath::IsFinite(Optimal) || Optimal <= 0.f)
	{
		Disable();
		return;
	}
	Percentage->Set(Optimal, ECVF_SetByTemp, ProfileTag);
	UDLSSLibrary::EnableDLSS(true);
#endif
}
