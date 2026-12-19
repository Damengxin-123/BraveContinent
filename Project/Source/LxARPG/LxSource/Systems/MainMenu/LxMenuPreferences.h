#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LxMenuPreferences.generated.h"

class USoundClass;
class USoundMix;

/** 本机显示设置中的 DLSS 超分辨率档位。 */
UENUM(BlueprintType,meta=(DisplayName="DLSS 超分辨率档位"))
enum class ELxDLSSPreset : uint8
{
	Off UMETA(DisplayName="关闭"),
	Quality UMETA(DisplayName="质量"),
	Balanced UMETA(DisplayName="平衡"),
	Performance UMETA(DisplayName="性能")
};

/** 帧率显示偏好变化通知，界面通过订阅恢复或停止采样。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FLxFrameRateDisplayChanged, bool);

/** 用户全局音量与操作偏好，与所有角色和地图存档独立。 */
UCLASS(config=GameUserSettings, DisplayName="全局菜单偏好")
class LXARPG_API ULxMenuPreferences : public UObject
{
	GENERATED_BODY()
public:
	/** 加载三类音量对应的声音类与项目基础混音。 */
	ULxMenuPreferences();

	/** 本机保存的超分辨率选择。 */
	UPROPERTY(Config)
	ELxDLSSPreset DLSSPreset = ELxDLSSPreset::Off;
	/** 当前图形设备是否支持 DLSS 超分辨率。 */
	static bool IsDLSSAvailable();
	/** 应用存档档位，并管理 DLSS 使用的内部渲染比例。 */
	void ApplyDLSS(UWorld* World) const;
	/** 是否显示帧率监测；默认保持原有显示行为。 */
	UPROPERTY(config, EditAnywhere, Category="设置|画面", DisplayName="显示帧率")
	bool bShowFrameRate = true;
	/** 应用偏好时通知所有已构建的帧率界面，无需后台轮询。 */
	FLxFrameRateDisplayChanged OnFrameRateDisplayChanged;
	/** 本机地图进入正式游玩后是否开放局域网主机，与角色和地图进度独立。 */
	UPROPERTY(config, EditAnywhere, Category="设置|联机", DisplayName="开放局域网联机")
	bool bLANHostingEnabled = false;
	/** 主音量比例，零为静音，一为默认音量。 */
	UPROPERTY(config, EditAnywhere, Category="设置|声音", DisplayName="主音量", meta=(ClampMin="0", ClampMax="1"))
	float MasterVolume = 1.f;
	/** 环境音量比例，零为静音，一为默认音量。 */
	UPROPERTY(config, EditAnywhere, Category="设置|声音", DisplayName="环境音量", meta=(ClampMin="0", ClampMax="1"))
	float AmbientVolume = 1.00f;
	/** 技能音量比例，零为静音，一为默认音量。 */
	UPROPERTY(config, EditAnywhere, Category="设置|声音", DisplayName="技能音量", meta=(ClampMin="0", ClampMax="1"))
	float SkillVolume = 1.00f;
	/** 背景音乐音量比例，零为静音，一为默认音量。 */
	UPROPERTY(config, EditAnywhere, Category="设置|声音", DisplayName="背景音乐音量", meta=(ClampMin="0", ClampMax="1"))
	float MusicVolume = 1.00f;
	/** 视角输入倍率，影响本地玩家的水平和垂直转向。 */
	UPROPERTY(config, EditAnywhere, Category="设置|操作", DisplayName="视角灵敏度", meta=(ClampMin="0.1", ClampMax="3"))
	float LookSensitivity = 1.f;
	/** 是否反转玩家视角的垂直输入。 */
	UPROPERTY(config, EditAnywhere, Category="设置|操作", DisplayName="反转垂直视角")
	bool bInvertLookY = false;
	/** 校验配置并把音量应用到当前世界的音频设备。 */
	void Apply(UWorld* World);
	/** 把主音量和三个独立音量应用到当前游戏世界的音频设备。 */
	void ApplyAudio(UWorld* World) const;
	/** 将自由输入限制在有效音量范围内。 */
	static float ClampVolume(float Value);

private:
	/** 各分类音量运行时叠加的基础混音。 */
	UPROPERTY()
	TObjectPtr<USoundMix> VolumeMix;
	/** 脚步、怪物、宝箱以及场景环境声使用的声音类。 */
	UPROPERTY()
	TObjectPtr<USoundClass> AmbientSoundClass;
	/** 普攻、格挡、命中和技能声使用的声音类。 */
	UPROPERTY()
	TObjectPtr<USoundClass> SkillSoundClass;
	/** 循环主题音乐使用的声音类。 */
	UPROPERTY()
	TObjectPtr<USoundClass> MusicSoundClass;
};
