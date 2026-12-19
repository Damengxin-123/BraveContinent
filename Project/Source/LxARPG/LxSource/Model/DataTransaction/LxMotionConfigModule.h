#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionProfile.h"
#include "LxMotionConfigModule.generated.h"

class ULxCharacterMovementManagementComponent;
class USkeleton;

/** 每个角色独立维护配置来源。共享动作集和规则资产始终只读。 */
UCLASS(DefaultToInstanced, EditInlineNew, DisplayName="运动动画配置模块")
class LXARPG_API ULxMotionConfigModule final : public UObject
{
	GENERATED_BODY()
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxCharacterMovementManagementComponent;
public:
	/** 通过管理组件的网络子对象列表复制运行期覆盖。 */
	virtual bool IsSupportedForNetworking() const override { return true; }
	/** 配置来源随角色复制。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 检查角色网格和配置。严格校验时遍历该资产的直接动画条目。 */
	bool Compatible(const ULxMotionSet* Set, bool bStrict = false) const;
	/** 获取有效基础配置，优先级为运行时、组件、角色。 */
	ULxMotionSet* Active() const;
	/** 合并默认规则、条件变体及动作覆盖。 */
	FLxResolvedMotion Resolve(ELxCharacterMotionType Motion, FGameplayTag Skill, FGameplayTag Variant = {}) const;
	/** 验证当前骨架是否接收该动画。 */
	bool Supports(const UAnimationAsset* Asset) const;
	/** 各种族共用的缺省动作参数。 */
	static FLxMotionStyle Defaults(ELxCharacterMotionType Motion);
private:
	/** 复制或本地更新时重建当前表现。 */
	UFUNCTION()
	void OnRep_Config();
	/** 所属运动组件。 */
	ULxCharacterMovementManagementComponent* Owner() const;
	/** 获取当前网格实际使用的骨架。 */
	const USkeleton* Skeleton() const;
	/** 运行中显式选用的共享资产。 */
	UPROPERTY(ReplicatedUsing=OnRep_Config)
	TObjectPtr<ULxMotionSet> RuntimeSet;
	/** 后加入客户端直接收到当前有效的覆盖列表。 */
	UPROPERTY(ReplicatedUsing=OnRep_Config)
	TArray<FLxMotionOverride> Layers;
};
