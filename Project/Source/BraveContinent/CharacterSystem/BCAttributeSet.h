#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Character/BCCharacterTypes.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCAttributeSet.generated.h"

class UBCCharacterContentComponent;

/** 由内容组件持有的属性模块；唯一数据存放在内容状态中。 */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced, meta=(DisplayName="角色属性模块"))
class BRAVECONTINENT_API UBCAttributeSet : public UObject
{
	GENERATED_BODY()
public:
	/** 接入所属角色内容。 */
	void Initialize(UBCCharacterContentComponent* InContent) { Content = InContent; }
	/** 运动层统一结算恢复和冲刺消耗。 */
	void AdvanceResources(float DeltaSeconds, bool bSprinting);
	/** 通过即时效果消费体力。 */
	UFUNCTION(BlueprintCallable, Category="角色|属性", meta=(DisplayName="尝试消耗体力"))
	bool TrySpendStamina(float Amount);
	/** 查询当前体力。 */
	UFUNCTION(BlueprintPure, Category="角色|属性", meta=(DisplayName="获取当前体力"))
	float GetStamina() const;
	/** 取得体力比例。 */
	float GetStaminaRatio() const;
	/** 将真实资源填入界面快照。 */
	void FillSnapshot(FBCCharacterSnapshot& Snapshot) const;
	/** 测试场地复位使用，不改动装备或持续效果。 */
	void ResetResources();
private:
	/** 数据的唯一所属内容组件。 */
	UPROPERTY(Transient)
	TObjectPtr<UBCCharacterContentComponent> Content;
};
