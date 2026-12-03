#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxBreakableComponent.generated.h"

/** 通知拥有者执行破坏后的业务和表现。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLxBroken);

/** 可挂到任意 Actor 的耐久组件，由服务器接收标准伤害事件。 */
UCLASS(ClassGroup=(Gameplay), meta=(BlueprintSpawnableComponent, DisplayName="可破坏组件"))
class LXARPG_API ULxBreakableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 启用破坏状态复制。 */
	ULxBreakableComponent();

	/** 初始化耐久并监听拥有者伤害。 */
	virtual void BeginPlay() override;

	/** 注册破坏状态网络复制。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 物件未被破坏且耐久系统启用时返回真。 */
	UFUNCTION(BlueprintPure, Category="破坏", meta=(DisplayName="能否破坏"))
	bool CanBreak() const { return bDamageEnabled && !bBroken && Durability > 0.00f; }

	/** 查询破坏后的持久状态。 */
	bool IsBroken() const { return bBroken; }

	/** 根据存档恢复破坏事实，交由调用者恢复表现。 */
	void RestoreBrokenState(bool bWasBroken);

	/** 物件破坏后触发，服务器和客户端均可绑定。 */
	UPROPERTY(BlueprintAssignable, Category="破坏", meta=(DisplayName="物件破坏"))
	FOnLxBroken OnBroken;
	/** 已破坏物件恢复时在接收复制的一端恢复表现。 */
	FSimpleMulticastDelegate OnRestored;

	/** 是否参与攻击伤害结算。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="破坏", meta=(DisplayName="允许破坏"))
	bool bDamageEnabled = true;

	/** 破坏需要消耗的耐久值。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="破坏", meta=(DisplayName="最大耐久", ClampMin="1.00"))
	float MaxDurability = 30.00f;

private:
	/** 服务器剩余耐久。 */
	float Durability = 0.00f;

	/** 物件是否已经破坏。 */
	UPROPERTY(ReplicatedUsing=OnRep_Broken)
	bool bBroken = false;

	/** 响应 Actor 的标准伤害事件。 */
	UFUNCTION()
	void HandleDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
		AController* Instigator, AActor* DamageCauser);

	/** 将破坏事件分发给本机表现。 */
	UFUNCTION()
	void OnRep_Broken();
};
