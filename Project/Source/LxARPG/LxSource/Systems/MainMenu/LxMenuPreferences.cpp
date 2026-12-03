#include "LxMenuPreferences.h"

#include "AudioDevice.h"
#include "Engine/World.h"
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
