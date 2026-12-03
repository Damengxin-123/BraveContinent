#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CharacterSystem/BCInteractable.h"
#include "BCCharacterInteractionComponent.generated.h"

/** 管理本角色候选对象与交互会话，场景碰撞体负责报告进入离开。 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=("角色"), meta=(BlueprintSpawnableComponent, DisplayName="角色交互组件"))
class BRAVECONTINENT_API UBCCharacterInteractionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	/** 低频检查当前会话是否失效。 */
	UBCCharacterInteractionComponent();
	/** 清理离开范围、销毁或换版本的当前会话。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** 退出角色时取消交互。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 注册候选对象，重复进入不重复添加。 */
	UFUNCTION(BlueprintCallable, Category="角色|交互", meta=(DisplayName="登记交互候选"))
	void RegisterCandidate(AActor* Provider);
	/** 提供方离开全部范围后注销。 */
	UFUNCTION(BlueprintCallable, Category="角色|交互", meta=(DisplayName="移除交互候选"))
	void UnregisterCandidate(AActor* Provider);
	/** 按实际距离排序的当前有效选项。 */
	UFUNCTION(BlueprintPure, Category="角色|交互", meta=(DisplayName="获取交互选项"))
	TArray<FBCInteractionOption> GetOptions() const;
	/** 校验来源、范围和版本后执行。 */
	UFUNCTION(BlueprintCallable, Category="角色|交互", meta=(DisplayName="请求角色交互"))
	FBCOperationResult TryInteract(AActor* Provider, int32 ExpectedRevision);
	/** 使用最近的当前选项。 */
	UFUNCTION(BlueprintCallable, Category="角色|交互", meta=(DisplayName="交互最近对象"))
	FBCOperationResult InteractNearest();
	/** 主动退出当前会话。 */
	UFUNCTION(BlueprintCallable, Category="角色|交互", meta=(DisplayName="取消角色交互"))
	void CancelInteraction();
	/** UI 展示当前可用提示。 */
	FText GetPrompt() const;
	/** 蓝图在完整交互结束后更新表现。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色|交互事件", meta=(DisplayName="角色交互完成"))
	void OnInteractionCompleted(AActor* Provider, const FBCOperationResult& Result);
	/** 会话失效通知，UI 可关闭对应业务窗口。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色|交互事件", meta=(DisplayName="角色交互会话结束"))
	void OnInteractionEnded();
private:
	/** 只保留候选弱引用，不延长场景对象寿命。 */
	TSet<TWeakObjectPtr<AActor>> Candidates;
	/** 当前会话对象。 */
	TWeakObjectPtr<AActor> CurrentProvider;
	/** 建立会话时使用的版本。 */
	int32 CurrentRevision = 0;
	/** 防止交互回调重复提交同一请求。 */
	bool bExecuting = false;
};
