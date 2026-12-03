#include "LxGameplayAudioSubsystem.h"

#include "Components/AudioComponent.h"
#include "LxSource/Systems/MainMenu/LxMenuPreferences.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** 建立不会跨关卡存活的本地循环声轨。 */
	UAudioComponent* StartLoop(UWorld& World, USoundBase* Sound, float Volume)
	{
		if (!Sound) return nullptr;
		UAudioComponent* Component = UGameplayStatics::CreateSound2D(&World, Sound, Volume, 1.00f, 0.00f, nullptr, false, false);
		if (Component) Component->FadeIn(1.25f);
		return Component;
	}
}

ULxGameplayAudioSubsystem::ULxGameplayAudioSubsystem()
{
	static const ConstructorHelpers::FObjectFinder<USoundBase> Music(
		TEXT("/Game/项目内容/功能资产/音效/音乐/海风小径.海风小径"));
	Theme = Music.Object;
	static const ConstructorHelpers::FObjectFinder<USoundBase> Ambience(
		TEXT("/Game/项目内容/功能资产/音效/环境/港湾风浪.港湾风浪"));
	HarborAmbience = Ambience.Object;
}

bool ULxGameplayAudioSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void ULxGameplayAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer) return;
	GetDefault<ULxMenuPreferences>()->ApplyAudio(&InWorld);
	if (!Playback) Playback = StartLoop(InWorld, Theme, 0.31f);
	if (!AmbiencePlayback && UGameplayStatics::GetCurrentLevelName(&InWorld) == TEXT("主关卡"))
		AmbiencePlayback = StartLoop(InWorld, HarborAmbience, 0.13f);
}

void ULxGameplayAudioSubsystem::Deinitialize()
{
	for (UAudioComponent* Component : {Playback.Get(), AmbiencePlayback.Get()})
	{
		if (!IsValid(Component)) continue;
		Component->Stop();
		Component->DestroyComponent();
	}
	Playback = nullptr;
	AmbiencePlayback = nullptr;
	Super::Deinitialize();
}
