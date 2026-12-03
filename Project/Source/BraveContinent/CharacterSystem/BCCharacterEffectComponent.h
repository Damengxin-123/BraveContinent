#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCCharacterEffectComponent.generated.h"

class UBCCharacterContentComponent;

/** 统一效果事务入口；拥有来源账本，内容组件拥有业务运行数据。 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=("角色"), meta=(BlueprintSpawnableComponent, DisplayName="角色效果组件"))
class BRAVECONTINENT_API UBCCharacterEffectComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	/** 启用 Buff 周期与过期维护。 */
	UBCCharacterEffectComponent();
	/** 绑定唯一内容数据源。 */
	void Initialize(UBCCharacterContentComponent* InContent);
	/** 结算 Buff 周期、到期和发起者销毁。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** 释放账本中的引用，角色退出时不广播中间卸装事件。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 校验整包，在副本中计算，成功后一次性提交。 */
	UFUNCTION(BlueprintCallable, Category="角色|效果", meta=(DisplayName="应用效果包"))
	FBCOperationResult ApplyPackage(const FBCEffectPackage& Package, const FBCEffectSource& Source);
	/** 单条词条与效果包共用完全相同的事务通道。 */
	UFUNCTION(BlueprintCallable, Category="角色|效果", meta=(DisplayName="应用词条"))
	FBCOperationResult ApplyEntry(const FBCGameplayEntry& Entry, const FBCEffectSource& Source, EBCApplyPolicy Policy);
	/** 撤销准确效果实例，同时清理它拥有的子效果。 */
	UFUNCTION(BlueprintCallable, Category="角色|效果", meta=(DisplayName="撤销效果句柄"))
	FBCOperationResult RevokeEffect(FGuid Handle);
	/** 撤销同一来源的全部持续贡献，保留其他来源。 */
	UFUNCTION(BlueprintCallable, Category="角色|效果", meta=(DisplayName="撤销效果来源"))
	FBCOperationResult RevokeSource(FGuid SourceId);
	/** 创建可复用来源；同一装备或技能实例应保存返回值。 */
	UFUNCTION(BlueprintPure, Category="角色|溯源", meta=(DisplayName="创建效果来源"))
	static FBCEffectSource MakeSource(EBCSourceKind Kind, FName Name, AActor* Instigator);
	/** 获取活动效果的只读副本。 */
	UFUNCTION(BlueprintPure, Category="角色|溯源", meta=(DisplayName="获取持续效果账本"))
	TArray<FBCActiveEffect> GetActiveEffects() const { return ActiveEffects; }
	/** 获取最近一百二十八条提交或撤销记录。 */
	UFUNCTION(BlueprintPure, Category="角色|溯源", meta=(DisplayName="获取操作溯源记录"))
	TArray<FBCEffectAudit> GetHistory() const { return History; }
	/** 查询持续效果的剩余秒数，常驻返回负一。 */
	UFUNCTION(BlueprintPure, Category="角色|效果", meta=(DisplayName="获取效果剩余时间"))
	float GetRemainingSeconds(FGuid Handle) const;
	/** 用于配置检查，叶子定义不允许递归授予其他业务定义。 */
	static bool ValidateLeafEntries(const TArray<FBCGameplayEntry>& Entries, FString& Error);
	/** 只读预检包，施法和交互可在提交前查询条件。 */
	FBCOperationResult PreviewPackage(const FBCEffectPackage& Package, const FBCEffectSource& Source) const;
	/** 每秒结算恢复及运动成本，不把每帧恢复写入历史。 */
	void AdvanceResources(float DeltaSeconds, bool bSprinting);
	/** 测试重置通过统一资源规范化提交。 */
	void ResetResources();
private:
	/** 在临时数据上解释全部词条，失败不触及正式数据。 */
	FBCOperationResult Prepare(const FBCEffectPackage& Package, const FBCEffectSource& Source,
		FBCContentState& Candidate, TArray<FBCActiveEffect>& CandidateEffects) const;
	/** 执行一个已经验证策略的即时词条。 */
	bool ApplyInstantEntry(const FBCGameplayEntry& Entry, const FBCEffectSource& Source, FGuid Receipt,
		FBCContentState& Candidate, TArray<FBCActiveEffect>& CandidateEffects, FString& Error) const;
	/** 整组移除句柄及子效果。 */
	void RemoveHandles(TSet<FGuid> Handles, FBCContentState& Candidate, TArray<FBCActiveEffect>& Effects) const;
	/** 提交状态、重算派生贡献并发送一次通知。 */
	void Commit(FBCContentState&& Candidate, TArray<FBCActiveEffect>&& Effects);
	/** 保存有限长度的业务来源记录。 */
	void Record(FGuid Handle, const FBCEffectSource& Source, FName Action, const FText& Description, const FBCEffectPackage* Package = nullptr);
	/** 事务关联的内容组件。 */
	UPROPERTY(Transient)
	TObjectPtr<UBCCharacterContentComponent> Content;
	/** 全部来源的持续贡献账本。 */
	UPROPERTY(Transient)
	TArray<FBCActiveEffect> ActiveEffects;
	/** 最近的操作记录，避免无界增长。 */
	UPROPERTY(Transient)
	TArray<FBCEffectAudit> History;
	/** 游戏会话时钟，暂停时不推进。 */
	double ClockSeconds = 0.00;
	/** 防止事件回调在原子提交中重新进入事务。 */
	bool bMutating = false;
};
