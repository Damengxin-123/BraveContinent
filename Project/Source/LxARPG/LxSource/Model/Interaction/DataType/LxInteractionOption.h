#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Model/Companion/LxCompanionTypes.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionEnum.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestHint.h"
#include "LxInteractionOption.generated.h"

class ULxInteractableComponent;
class ULxInteractionNode;
class ULxDriverSeatComponent;
class UTexture2D;

/** 交互UI展示和回传用的轻量选项数据。 */
USTRUCT(BlueprintType, DisplayName="交互选项")
struct FLxInteractionOption
{
	GENERATED_BODY()

	/** 选项直接显示的文本，支持本地化。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", DisplayName="提示文本")
	FText PromptText;

	/** 由选项功能或节点配置确定的突出显示类型。 */
	UPROPERTY(BlueprintReadOnly, Category="交互|显示", DisplayName="选项强调类型")
	ELxInteractionEmphasis Emphasis = ELxInteractionEmphasis::None;

	/** 根据实际功能与数据补充显示的重点。 */
	UPROPERTY(BlueprintReadOnly, Category="交互|显示", DisplayName="强调内容")
	FText EmphasisText;

	/** 在界面中附加摘要，保留原提示供业务与蓝图使用。 */
	FText GetDisplayText() const
	{
		if (PromptText.IsEmpty()) return EmphasisText;
		return EmphasisText.IsEmpty() ? PromptText
			: FText::Format(NSLOCTEXT("InteractionOption", "EmphasizeDetails", "{0}  ·  {1}"), PromptText, EmphasisText);
	}

	/** 节点配置的交互图标；为空时由入口界面按类型回退，拾取始终使用统一表现。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", DisplayName="交互图标")
	TSoftObjectPtr<UTexture2D> InteractionIcon;

	/** 此选项生成时对应的任务提示。 */
	UPROPERTY(BlueprintReadOnly, Category="交互|任务", DisplayName="任务提示状态")
	ELxQuestHint QuestHint = ELxQuestHint::None;

	/** 当前选项对应的交互类型。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", DisplayName="交互类型")
	ELxInteractionActionType InteractionType = ELxInteractionActionType::Dialogue;

	/** 当前选项对应的交互节点。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", DisplayName="交互节点")
	TObjectPtr<ULxInteractionNode> InteractionNode = nullptr;

	/** 产生该选项的可交互对象组件。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", DisplayName="来源交互组件")
	TObjectPtr<ULxInteractableComponent> SourceInteractionComponent = nullptr;

	/** 驾驶和退出驾驶选项直接指向驾驶位，无需配置交互树。 */
	UPROPERTY(BlueprintReadOnly, Category="交互|驾驶", DisplayName="驾驶位")
	TObjectPtr<ULxDriverSeatComponent> DriverSeat = nullptr;

	/** 附近队伍交互对应的角色。 */
	UPROPERTY(BlueprintReadOnly, Category="交互|伙伴", DisplayName="伙伴交互对象")
	TObjectPtr<ALxAICharacter> PartyCharacter = nullptr;

	/** 固定选项生成时的意图，防止入队请求因身份变化而变成离队。 */
	UPROPERTY(BlueprintReadOnly, Category="交互|伙伴", DisplayName="伙伴操作")
	ELxPartyInteraction PartyAction = ELxPartyInteraction::Recruit;

	/** 是否为返回上级选项。 */
	UPROPERTY(BlueprintReadOnly, Category="交互", DisplayName="是否返回选项")
	bool bIsBackOption = false;

	/** 一组配方共用一个制作入口，原节点仍用于返回上级和校验来源。 */
	UPROPERTY(BlueprintReadOnly, Category="交互|物品制作", DisplayName="打开物品制作")
	bool bOpensItemCrafting = false;

	/** 判断该选项是否仍然可以被玩家交互组件处理。 */
	bool IsValid() const
	{
		return DriverSeat != nullptr || PartyCharacter != nullptr || bIsBackOption
			|| (InteractionNode != nullptr && SourceInteractionComponent != nullptr);
	}
};

/** 交互选项列表更新事件，主要供交互界面或 AI 控制器绑定。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxInteractionOptionListUpdated, const TArray<FLxInteractionOption>&);
/** 交互选项成功执行事件。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxInteractionOptionExecuted, const FLxInteractionOption&);
/** 交互选项被激活事件，交互类型单独传出以便界面快速完成路由。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnLxInteractionOptionActivated, const FLxInteractionOption&, ELxInteractionActionType);
/** 当前交互被取消事件。 */
DECLARE_MULTICAST_DELEGATE(FOnLxInteractionCancelled);
