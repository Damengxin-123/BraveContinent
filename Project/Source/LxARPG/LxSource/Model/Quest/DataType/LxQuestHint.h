#pragma once

#include "CoreMinimal.h"
#include "LxQuestRuntimeData.h"
#include "LxQuestHint.generated.h"

/** 任务交互在本地界面上的提示，按从低到高的头顶显示优先级排列。 */
UENUM(BlueprintType)
enum class ELxQuestHint : uint8
{
	/** 当前没有可显示的任务。 */
	None UMETA(DisplayName="无任务提示"),
	/** 任务已接取，目标尚未完成。 */
	InProgress UMETA(DisplayName="进行中"),
	/** 当前角色满足接取条件。 */
	Available UMETA(DisplayName="可接取"),
	/** 任务已达成目标，等待玩家提交。 */
	ReadyToSubmit UMETA(DisplayName="待提交"),
};

namespace LxQuestHint
{
	/** 将角色任务状态与接取条件统一映射为交互提示。 */
	inline ELxQuestHint FromState(ELxQuestRuntimeState State, bool bCanAccept)
	{
		switch (State)
		{
		case ELxQuestRuntimeState::InProgress: return ELxQuestHint::InProgress;
		case ELxQuestRuntimeState::ReadyToSubmit: return ELxQuestHint::ReadyToSubmit;
		case ELxQuestRuntimeState::NotAccepted: return bCanAccept ? ELxQuestHint::Available : ELxQuestHint::None;
		default: return ELxQuestHint::None;
		}
	}

	/** 获取头顶与对话选项共用的任务符号。 */
	inline FText GetSymbol(ELxQuestHint Hint)
	{
		if (Hint == ELxQuestHint::None) return FText::GetEmpty();
		return FText::FromString(Hint == ELxQuestHint::Available ? TEXT("!") : TEXT("?"));
	}

	/** 获取头顶与对话选项共用的任务状态颜色。 */
	inline FColor GetColor(ELxQuestHint Hint)
	{
		return Hint == ELxQuestHint::InProgress ? FColor(148, 148, 148) : FColor(255, 220, 64);
	}
}
