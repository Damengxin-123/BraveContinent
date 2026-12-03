#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CharacterSystem/BCInteractable.h"
#include "BCInteractionActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;

/** 可直接配置奖励的交互提供方，也可派生蓝图实现门、补给点等表现。 */
UCLASS(Blueprintable, meta=(DisplayName="角色交互提供方"), hidecategories=(Replication, Input, HLOD))
class BRAVECONTINENT_API ABCInteractionActor : public AActor, public IBCInteractable
{
	GENERATED_BODY()
public:
	/** 创建可见外形和仅查询的交互体积。 */
	ABCInteractionActor();
	/** 配置范围并补登记已经重叠的角色。 */
	virtual void BeginPlay() override;
	/** 注销所有范围中的角色。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 读取最新可用状态。 */
	virtual FBCInteractionOption GetInteractionOption_Implementation(ABCCharacter* Character) const override;
	/** 重验距离和版本后，经效果组件原子提交奖励。 */
	virtual FBCOperationResult ExecuteInteraction_Implementation(ABCCharacter* Character, int32 ExpectedRevision) override;
	/** 交互显示名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互", meta=(DisplayName="交互提示"))
	FText Prompt = FText::FromString(TEXT("领取补给"));
	/** 中心距离，以米为单位。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互", meta=(DisplayName="交互距离", Units="m", ClampMin="0.10"))
	float RangeMeters = 3.00f;
	/** 成功提交后关闭此入口。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互", meta=(DisplayName="仅可完成一次"))
	bool bOneShot = true;
	/** 一次交互内整包提交的即时词条。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互", meta=(DisplayName="交互效果"))
	TArray<FBCGameplayEntry> RewardEntries;
	/** 成功提交后执行表现，不能在此再次发放奖励。 */
	UFUNCTION(BlueprintImplementableEvent, Category="交互|事件", meta=(DisplayName="交互业务已完成"))
	void OnInteractionCommitted(ABCCharacter* Character);
protected:
	/** 可配置外形，不承担交互数据真值。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="交互", meta=(DisplayName="外形"))
	TObjectPtr<UStaticMeshComponent> Appearance;
	/** 重叠体积只查询玩家胶囊，不阻挡运动。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="交互", meta=(DisplayName="交互范围"))
	TObjectPtr<USphereComponent> Range;
private:
	/** 进入范围时登记一次候选。 */
	UFUNCTION()
	void OnRangeBegin(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComponent, int32 BodyIndex, bool bFromSweep, const FHitResult& Hit);
	/** 离开范围时清理候选和会话。 */
	UFUNCTION()
	void OnRangeEnd(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComponent, int32 BodyIndex);
	/** 每个场景实例自己的交互来源。 */
	FBCEffectSource Source;
	/** 当前运行版本。 */
	int32 Revision = 1;
	/** 一次性奖励的运行状态。 */
	bool bCompleted = false;
	/** 防止效果广播回调导致同一提供方重复提交。 */
	bool bCommitting = false;
};
