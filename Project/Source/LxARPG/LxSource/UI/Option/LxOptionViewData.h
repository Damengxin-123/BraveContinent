#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionEnum.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestHint.h"
#include "LxOptionViewData.generated.h"

class UTexture2D;

/** 选项触发回调，参数为数据提供方指定的选项编号。 */
DECLARE_DELEGATE_OneParam(FOnLxOptionTriggered, int32);

/** ListView 使用的选项数据；选中状态由数据提供方维护。 */
UCLASS(BlueprintType, DisplayName="选项视图数据")
class LXARPG_API ULxOptionViewData : public UObject
{
	GENERATED_BODY()

public:
	/** 显示给用户的选项文本。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="选项UI", DisplayName="选项文本")
	FText OptionText;

	/** 该选项应使用的交互突出显示。 */
	UPROPERTY(BlueprintReadOnly, Category="选项UI|显示", DisplayName="选项强调类型")
	ELxInteractionEmphasis Emphasis = ELxInteractionEmphasis::None;

	/** 对话条目前端显示的任务提示状态。 */
	UPROPERTY(BlueprintReadOnly, Category="选项UI|显示", DisplayName="任务提示状态")
	ELxQuestHint QuestHint = ELxQuestHint::None;

	/** 选项图标的软引用；对话等不需要图标的旧条目可保持为空。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="选项UI|显示", DisplayName="选项图标")
	TSoftObjectPtr<UTexture2D> OptionIcon;

	/** 当前真实输入绑定的显示文字，不在界面代码中固定为某个按键。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="选项UI|显示", DisplayName="触发按键文字")
	FText TriggerKeyText;

	/** 仅选中的入口选项显示触发按键，旧对话数据默认不显示。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="选项UI|显示", DisplayName="显示触发按键")
	bool bShowTriggerKey = false;

	/** 选项的业务选中状态，与 ListView 自身的选择状态独立。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="选项UI", DisplayName="是否选中")
	bool bSelected = false;

	/** 回调使用的选项编号，不要求等于列表下标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="选项UI", DisplayName="选项编号")
	int32 OptionIndex = INDEX_NONE;

	/** 由 C++ 数据提供方绑定；绑定 UObject 成员时使用 BindUObject。 */
	FOnLxOptionTriggered OnOptionTriggered;
};
