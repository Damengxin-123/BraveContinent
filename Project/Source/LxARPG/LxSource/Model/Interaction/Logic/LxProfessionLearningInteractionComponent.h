#pragma once

#include "LxInteractionActionComponentBase.h"
#include "LxProfessionLearningInteractionComponent.generated.h"

/** NPC 的即时职业教学，使用当前节点与正式职业学习条件。 */
UCLASS(BlueprintType, DisplayName="职业教学交互模块")
class LXARPG_API ULxProfessionLearningInteractionComponent : public ULxInteractionActionComponentBase
{
	GENERATED_BODY()

public:
	/** 注册学习职业行为，不打开第二个功能窗口。 */
	ULxProfessionLearningInteractionComponent();
	/** 将当前节点配置的职业交给运行时模块。 */
	void SetProfession(FGameplayTag InProfession) { Profession = InProfession; }
	/** 根据实际配置显示职业名称。 */
	virtual FText GetPromptText() const override;
	/** 需要仍可学习且满足该职业的前置条件。 */
	virtual bool CheckInteractionRequirement_Implementation(ULxPlayerInteractionModule* Player) const override;
	/** 主机执行学习，访客提交 NPC、节点编号及交互树版本。 */
	virtual bool ExecuteInteraction_Implementation(ULxPlayerInteractionModule* Player) override;

private:
	/** 由 NPC 教授的稳定职业标识。 */
	FGameplayTag Profession;
};
