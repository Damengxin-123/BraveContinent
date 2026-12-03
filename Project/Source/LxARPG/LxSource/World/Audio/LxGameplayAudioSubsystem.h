#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxGameplayAudioSubsystem.generated.h"

class UAudioComponent;
class USoundBase;

/** 每个游戏世界独立管理本地混音、循环配乐和场景底音。 */
UCLASS()
class ULxGameplayAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 加载港城主题及风浪底音。 */
	ULxGameplayAudioSubsystem();

	/** 游戏世界开始时应用本机音量并淡入循环声轨。 */
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** 世界销毁时结束播放。 */
	virtual void Deinitialize() override;

protected:
	/** 只为实际游戏和关卡预览建立播放服务。 */
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	/** 项目的循环主题音乐。 */
	UPROPERTY()
	TObjectPtr<USoundBase> Theme;

	/** 当前世界的音乐播放组件。 */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Playback;

	/** 港城关卡使用的风浪循环。 */
	UPROPERTY()
	TObjectPtr<USoundBase> HarborAmbience;

	/** 当前世界的环境底音播放组件。 */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AmbiencePlayback;
};
