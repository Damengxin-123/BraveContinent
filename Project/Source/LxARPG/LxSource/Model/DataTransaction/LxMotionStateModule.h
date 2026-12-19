#pragma once

#include "CoreMinimal.h"
#include "LxMotionStateTypes.h"
#include "LxMotionStateModule.generated.h"

class ULxCharacterMovementManagementComponent;
class ULxCharacterDataTransactionComponent;

/** 区分采样事实和显式请求，动作实例独立于数据管理中的业务状态。 */
UCLASS(DefaultToInstanced, EditInlineNew, DisplayName="运动状态管理模块")
class LXARPG_API ULxMotionStateModule final : public UObject
{
	GENERATED_BODY()
	friend class ULxCharacterMovementManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
public:
	/** 仅同步权威端主动提出的表现请求，步态与姿态由现有信号重建。 */
	virtual bool IsSupportedForNetworking() const override { return true; }
	/** 登记复制字段。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 查询指定通道当前实例，独占动作使用动作通道。 */
	const FLxMotionState* Current(bool bAction) const;
	/** 读取实例的只读快照。 */
	const FLxMotionState* Find(FGuid Id) const;
	/** 采集有效状态，按需包括暂时压制的状态。 */
	void Snapshot(TArray<FLxMotionState>& Out, bool bIncludeSuppressed) const;
	/** 获取所有生效的标签，含动作变体。 */
	FGameplayTagContainer Tags() const;
	/** 由事务显式发起的状态使用请求值，自动步态使用物理速度。 */
	bool IsRequested(FGuid Id) const;
	/** 查询实例的世界时间进度。 */
	float Elapsed(FGuid Id) const;
private:
	/** 显式状态的播放调整，技能和战斗动作仍由战斗组件控制。 */
	bool SetPlayback(FGuid Id, float Value, bool bPosition);
	/** 保持原生状态的实例编号，刷新速度不会重启动画。 */
	void UpdateSignal(const FLxCharacterMotionSignal& Signal, bool bAction);
	/** 新增与移除行为姿态。 */
	void SetPosture(ELxCharacterMotionType Motion, bool bActive);
	/** 更新死亡或休息时的屏蔽规则。 */
	void SetExclusive(ELxCharacterMotionType Motion, bool bActive);
	/** 同步技能保持阶段。 */
	void Hold(bool bHeld, float Position = -1.00f);
	/** 按共享规则提交一个表现请求。 */
	FGuid Request(const FLxMotionStateRequest& Input);
	/** 按实例或来源结束显式请求，不能撤销采样或业务状态。 */
	int32 Remove(FGuid Id, FName Source, bool bInterrupt);
	/** 更新显式请求阶段。 */
	bool SetPhase(FGuid Id, ELxMotionPhase Phase);
	/** 回收过期状态。 */
	void Advance();
	/** 卸载时清理全部来源。 */
	void Reset();
	/** 由复制状态重建表现层。 */
	UFUNCTION()
	void OnRep_Requests();
	/** 选定基础和动作实例，并合并多次重入导致的刷新。 */
	void Resolve(bool bRefreshBase = false, bool bNotify = true);
	/** 查询角色管理组件。 */
	ULxCharacterMovementManagementComponent* Owner() const;
	/** 读取服务器时间。 */
	double Now() const;
	/** 行为采样、生命周期与姿态状态。 */
	TArray<FLxMotionState> Automatic;
	/** 结构简单且低频变更的显式状态，按编号支持晚加入。 */
	UPROPERTY(ReplicatedUsing=OnRep_Requests)
	TArray<FLxMotionState> Requests;
	/** 当前步态编号。 */
	FGuid BaseId;
	/** 当前动作编号。 */
	FGuid ActionId;
	/** 下次需要过期检查的时间。 */
	double NextExpiry = TNumericLimits<double>::Max();
	/** 刷新时将回调引起的更新合并到下一次循环。 */
	bool bResolving = false;
	/** 记录重入更新。 */
	bool bPending = false;
	/** 同一基础信号的速度变化。 */
	bool bBaseDirty = false;
	/** 记录需要通知观察者的结构变化。 */
	bool bNotifyDirty = false;
};
