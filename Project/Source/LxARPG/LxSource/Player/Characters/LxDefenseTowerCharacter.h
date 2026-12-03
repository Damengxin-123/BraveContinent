#pragma once

#include "CoreMinimal.h"
#include "LxAICharacter.h"
#include "LxDefenseTowerCharacter.generated.h"

class ALxDefenseTowerBeamSkill;
class ULxInstantCombatRuntime;
class UStaticMeshComponent;

/** 玩家阵营的固定防御塔，独立维持最多四个敌对目标的光束。 */
UCLASS(Blueprintable, HideCategories=(Input, Pawn, Camera, Animation, "角色配置|AI", "角色配置|怪物掉落", "AI|刷怪点"),
	meta=(DisplayName="晶石防御塔"))
class LXARPG_API ALxDefenseTowerCharacter : public ALxAICharacter
{
	GENERATED_BODY()

public:
	/** 建立塔身、塔顶释放锚点与静止角色配置。 */
	ALxDefenseTowerCharacter();

	/** 执行通用角色初始化，并应用玩家默认阵营。 */
	virtual void InitialCharacterInformation() override;
	/** 塔倒塌时直接走原有生命周期，无需配置死亡指令。 */
	virtual bool ShouldDeferDeathToBehaviorTree() const override { return false; }

protected:
	/** 启动死亡监听并锁定角色移动。 */
	virtual void BeginPlay() override;

	/** 销毁全部持续技能。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend class ULxInstantCombatRuntime;
	/** 保留有效的已有目标，并按距离填补空余名额。 */
	void UpdateTargets();

	/** 用同一范围、阵营及视线条件检查候选和已锁定目标。 */
	bool CanTrack(const ALxBaseCharacter* Target, double RangeSquared, const FVector& Origin) const;

	/** 防御塔死亡时立即结束所有光束。 */
	void HandleTowerStateChanged(ELxCharacterState State);

	/** 销毁当前所有光束，并移除各自维持的燃烧。 */
	void ClearBeams();

	/** 原有晶石防御塔静态网格体。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="防御塔|外观", meta=(DisplayName="塔身网格体", AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> TowerMesh;

	/** 以角色位置为中心的圆球攻击范围，单位为米。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="防御塔|攻击", meta=(DisplayName="攻击半径（米）", ClampMin="0.01", Units="m", Delta="0.01", AllowPrivateAccess="true"))
	float AttackRangeMeters = 24.00f;

	/** 持续锁定目标所用的晶石光束技能类。 */
	UPROPERTY(EditDefaultsOnly, Category="防御塔|攻击", meta=(DisplayName="晶石光束技能"))
	TSubclassOf<ALxDefenseTowerBeamSkill> BeamSkillClass;

	/** 每个目标独占一条光束，弱引用允许目标和技能自行结束。 */
	TMap<TWeakObjectPtr<ALxBaseCharacter>, TWeakObjectPtr<ALxDefenseTowerBeamSkill>> ActiveBeams;
};
