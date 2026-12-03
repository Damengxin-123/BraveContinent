#pragma once
#include "CoreMinimal.h"
#include "LxSource/Model/Skill/Logic/SkillUnit/LxDirectHitAreaSkillUnitActor.h"
#include "LxMigrationPulse.generated.h"
class USphereComponent;

/** 使用原生碰撞体演示技能命中，不依赖外部网格或特效资产。 */
UCLASS(meta=(DisplayName="测试冲击范围"))
class LXARPG_API ALxMigrationPulse : public ALxDirectHitAreaSkillUnitActor
{
    GENERATED_BODY()
public:
    /** 建立半径3.00米的查询碰撞。 */
    ALxMigrationPulse();
    /** 显示短暂调试轮廓并执行原生技能流程。 */
    virtual void ActivateSkillUnit_Implementation() override;
private:
    /** 只参与重叠查询，不阻挡角色。 */
    UPROPERTY(VisibleAnywhere, Category="测试技能", meta=(DisplayName="范围判定"))
    TObjectPtr<USphereComponent> QuerySphere;
};
