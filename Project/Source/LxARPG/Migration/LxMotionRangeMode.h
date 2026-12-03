#pragma once

#include "CoreMinimal.h"
#include "LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "GameplayTagContainer.h"
#include "LxMotionRangeMode.generated.h"

class ALxPlayerCharacter;
class ALxBaseCharacter;

/** 架构试验场直接运行时，接管场内橙色人形并准备可反复击倒的靶子。 */
UCLASS(DisplayName="人形动作试验模式")
class LXARPG_API ALxMotionRangeMode : public ALxARPGGameMode
{
	GENERATED_BODY()
public:
	/** 识别直接进入关卡的本地练习，已选档的会话沿用父类流程。 */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& Error) override;
	/** 首次登录时接管已放置的人形，避免生成第二个玩家。 */
	virtual void RestartPlayer(AController* Controller) override;
	/** 兼容控制器主动请求创建角色的入口。 */
	virtual APawn* SpawnPlayerCharacter(AController* Controller) override;
	/** 角色组件就绪后装备法杖、绑定试验操作和靶子复位。 */
	virtual void StartPlay() override;
private:
	/** 直接选择法杖，重复选择保留当前实例。 */
	void EquipStaff() { EquipPracticeWeapon(false); }
	/** 直接选择战锤，重复选择保留当前实例。 */
	void EquipHammer() { EquipPracticeWeapon(true); }
	/** 首次选择创建练习装备，再次选择走背包交换。 */
	void EquipPracticeWeapon(bool bHammer);
	/** 仅在大陆本地试玩中，按装备栏的实际状态穿脱疾风靴。 */
	void ToggleTravelBoots();
	/** 大陆试玩在穿鞋前记录的移速，避免调整步速时抵消装备加成，单位米每秒。 */
	float TravelSpeedReference = 0.00f;
	/** 切换步速时用角色实际属性换算倍率，保留角色运动层的加速过程。 */
	void AdjustSpeed(float DeltaMetersPerSecond);
	/** 将试验步速调低半米每秒。 */
	void WalkSlower() { AdjustSpeed(-0.50f); }
	/** 将试验步速调高半米每秒。 */
	void WalkFaster() { AdjustSpeed(0.50f); }
	/** 相同输入帧只应用一次步速增减。 */
	uint64 LastSpeedChangeFrame = MAX_uint64;
	/** 当前未按冲刺键时的地面目标速度，单位米每秒。 */
	float WalkMetersPerSecond = 1.65f;
	/** 监听靶子实际死亡，给物理倒地留出演示时间。 */
	void TargetLifeChanged(bool bAlive, FGameplayTag State);
	/** 在标记位置恢复同一具靶子的生命、姿势和碰撞。 */
	void ResetTarget();
	/** 当前关卡中供直接操控的角色。 */
	UPROPERTY(Transient) TObjectPtr<ALxPlayerCharacter> PracticePlayer;
	/** 接受正式角色伤害流程的固定靶。 */
	UPROPERTY(Transient) TObjectPtr<ALxBaseCharacter> Target;
	/** 靶子的初始位置和朝向。 */
	FTransform TargetStart;
	/** 父类的存档会话和直接运行的练习使用各自的出生入口。 */
	bool bDirectPractice = false;
	/** 死亡后延迟复位的计时器。 */
	FTimerHandle ResetTimer;
};
