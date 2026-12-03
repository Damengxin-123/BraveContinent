#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCInteractable.generated.h"

class ABCCharacter;

/** 当前交互选项，版本用于拒绝陈旧界面请求。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色交互选项"))
struct BRAVECONTINENT_API FBCInteractionOption
{
	GENERATED_BODY()
	/** 提供方。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", meta=(DisplayName="交互对象"))
	TObjectPtr<AActor> Target = nullptr;
	/** 可显示的操作文字。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", meta=(DisplayName="交互文字"))
	FText Label;
	/** 提供方运行版本。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", meta=(DisplayName="选项版本"))
	int32 Revision = 0;
	/** 有效距离，单位米。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", meta=(DisplayName="交互距离", Units="m"))
	float RangeMeters = 3.00f;
	/** 当前选项是否有效。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", meta=(DisplayName="允许交互"))
	bool bAvailable = false;
};

/** 任意场景对象均可实现的交互契约。 */
UINTERFACE(BlueprintType, meta=(DisplayName="角色可交互接口"))
class BRAVECONTINENT_API UBCInteractable : public UInterface
{
	GENERATED_BODY()
};

/** 由提供方描述选项，角色组件复查资格后请求执行。 */
class BRAVECONTINENT_API IBCInteractable
{
	GENERATED_BODY()
public:
	/** 查询当前已提交的选项信息。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互", meta=(DisplayName="读取角色交互选项"))
	FBCInteractionOption GetInteractionOption(ABCCharacter* Character) const;
	/** 执行前必须重新检查版本和业务条件。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互", meta=(DisplayName="执行角色交互"))
	FBCOperationResult ExecuteInteraction(ABCCharacter* Character, int32 ExpectedRevision);
};
