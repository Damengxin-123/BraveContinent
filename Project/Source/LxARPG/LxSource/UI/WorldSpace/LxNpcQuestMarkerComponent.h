#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestHint.h"
#include "LxNpcQuestMarkerComponent.generated.h"

class ULxInteractableComponent;
class ULxLocalPlayerSubsystem;
class STextBlock;

/** 本地 NPC 任务符号，位于现有名牌上方，面向镜头并接受场景遮挡。 */
UCLASS(NotBlueprintable)
class ULxNpcQuestMarkerComponent : public UWidgetComponent
{
	GENERATED_BODY()

public:
	/** 配置世界空间文字及其显示单位。 */
	ULxNpcQuestMarkerComponent();

	/** 初始化交互来源，并复用已有的 NPC 名牌。 */
	void SetPresentationSource(ULxInteractableComponent* Source, UWidgetComponent* Nameplate);

	/** 任务进度或交互树变化后重新计算当前符号。 */
	void RefreshHint();

protected:
	/** 连接本地任务同步模块并立即更新。 */
	virtual void BeginPlay() override;

	/** 和本地任务同步模块解除绑定。 */
	virtual void EndPlay(EEndPlayReason::Type Reason) override;

	/** 仅在任务提示可见时更新世界位置和朝向。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	/** 提供当前交互树的场景组件。 */
	TWeakObjectPtr<ULxInteractableComponent> InteractionSource;

	/** 复用 NPC 的原头顶名牌，保持蓝图布局与内容。 */
	TWeakObjectPtr<UWidgetComponent> NameWidget;

	/** 缓存所属本地玩家，用于查询本地角色及生命周期解绑。 */
	TWeakObjectPtr<ULxLocalPlayerSubsystem> LocalPlayerSystem;

	/** 世界空间控件内复用的文字节点。 */
	TSharedPtr<STextBlock> Glyph;

	/** 已提交给渲染组件的提示，避免重复更新字形和颜色。 */
	ELxQuestHint DisplayedHint = ELxQuestHint::None;
};
