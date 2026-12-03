#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "LxGameplayAudioComponent.generated.h"

class ACharacter;
class USoundAttenuation;
class USoundBase;

/** 角色与战斗系统共用的空间音效事件。 */
UENUM(meta=(DisplayName="音效事件"))
enum class ELxGameplaySound : uint8
{
	FootstepA UMETA(DisplayName="脚步一"),
	FootstepB UMETA(DisplayName="脚步二"),
	Landing UMETA(DisplayName="落地"),
	MonsterAlert UMETA(DisplayName="怪物警戒"),
	MonsterHurt UMETA(DisplayName="怪物受击"),
	MonsterDeath UMETA(DisplayName="怪物倒下"),
	Punch UMETA(DisplayName="挥拳"),
	Swing UMETA(DisplayName="武器挥击"),
	Impact UMETA(DisplayName="攻击命中"),
	Block UMETA(DisplayName="盾牌格挡"),
	Projectile UMETA(DisplayName="远程发射"),
	Beam UMETA(DisplayName="光束启动"),
	Burst UMETA(DisplayName="范围爆发"),
	Cast UMETA(DisplayName="魔法释放")
};

/** 按移动状态生成脚步，并将权威战斗事件转为空间音效。 */
UCLASS(HideCategories=(ComponentTick, Activation, Cooking, Tags, AssetUserData, Navigation, ComponentReplication),
	meta=(DisplayName="角色音效组件"))
class LXARPG_API ULxGameplayAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 配置默认音色及角色声音的更新频率。 */
	ULxGameplayAudioComponent();

	/** 在角色位置发出一次权威音效。 */
	static void Emit(const AActor* Actor, ELxGameplaySound Event);

	/** 在命中点或技能生成点发出一次权威音效。 */
	static void EmitAt(const AActor* Actor, ELxGameplaySound Event, const FVector& Location);

protected:
	/** 在没有声音输出的专用服务器上停用移动音效更新。 */
	virtual void BeginPlay() override;

	/** 用角色地面速度累积步距，并在离地后的首次着地播放落地声。 */
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** 在所有可见客户端上播放权威事件，允许过期事件丢弃。 */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSound(ELxGameplaySound Event, FVector_NetQuantize Location);

	/** 在当前客户端播放声音，并变化普通脚步与挥击的音高。 */
	void PlayAt(ELxGameplaySound Event, const FVector& Location, float Volume = 1.00f);

	/** 配置角色各事件的声音，允许按怪物或角色蓝图覆盖个别音色。 */
	UPROPERTY(EditDefaultsOnly, Category="音频", meta=(DisplayName="事件音效"))
	TMap<ELxGameplaySound, TObjectPtr<USoundBase>> Sounds;

	/** 角色声音使用的空间衰减。 */
	UPROPERTY()
	TObjectPtr<USoundAttenuation> Attenuation;

	/** 权威端上次播放事件的时间，单位秒。 */
	TMap<ELxGameplaySound, double> LastEventSeconds;

	/** 自上个脚步起的累计距离，单位米。 */
	float StepMeters = 0.00f;

	/** 当前下落过程中采样到的最大下落速度，单位米每秒。 */
	float FallSpeedMetersPerSecond = 0.00f;

	/** 是否轮换到另一条脚步音色。 */
	bool bAlternateFootstep = false;
};
