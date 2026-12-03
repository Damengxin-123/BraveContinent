#pragma once

#include "CoreMinimal.h"
#include "Character/BCCharacter.h"
#include "BCMonsterCharacter.generated.h"

/** 共用角色五组件的练习怪，提供最小追击与攻击示例。 */
UCLASS(Blueprintable, meta=(DisplayName="基础怪物角色"))
class BRAVECONTINENT_API ABCMonsterCharacter : public ABCCharacter
{
	GENERATED_BODY()
public:
	/** 设置敌对阵营、AI 控制器和独立角色配置。 */
	ABCMonsterCharacter();
	/** 低频产生世界方向移动请求及技能请求。 */
	virtual void Tick(float DeltaSeconds) override;
	/** 关闭后可作为静止测试单位使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="怪物", meta=(DisplayName="启用练习行为"))
	bool bEnablePracticeAI = true;
	/** 主动发现玩家的距离，单位米。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="怪物", meta=(DisplayName="发现距离", Units="m", ClampMin="0.00"))
	float DetectionMeters = 7.00f;
private:
	/** 决策更新累计秒数。 */
	float DecisionElapsed = 0.00f;
	/** 记录上次练习 AI 决策是否发现敌人。 */
	bool bHadPracticeTarget = false;
};
