#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LocalRenderManager.h"
#include "LocalSceneryPolicyComponent.generated.h"

/** 普通景观对象的本地表现档位。 */
UENUM(BlueprintType,meta=(DisplayName="本地景观档位"))
enum class ELocalSceneryDetail : uint8
{
    Near UMETA(DisplayName="近景"), Middle UMETA(DisplayName="中景"), Far UMETA(DisplayName="远景"), Dormant UMETA(DisplayName="超出表现范围")
};

/** 通知宿主切换表现，实际对象的碰撞、存档和复制由宿主继续管理。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLocalSceneryDetailChanged,ELocalSceneryDetail,Detail);

/** 让普通景观蓝图接入统一分帧检查，只在跨档时发出事件。 */
UCLASS(ClassGroup=(Rendering),meta=(BlueprintSpawnableComponent,DisplayName="本地景观分档"),HideCategories=(Replication,AssetUserData,ComponentTick,Navigation,Activation))
class MEADOWSCENES_API ULocalSceneryPolicyComponent final : public UActorComponent, public ILocalRenderPolicy
{
    GENERATED_BODY()
public:
    /** 在此距离以内使用近景表现。 */ UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="景观分档",meta=(DisplayName="近景距离（米）",ClampMin="0.00")) float NearMeters=30.00f;
    /** 在此距离以内可使用中景表现。 */ UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="景观分档",meta=(DisplayName="中景距离（米）",ClampMin="0.00")) float MiddleMeters=100.00f;
    /** 超过此距离通知宿主停止非必要表现。 */ UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="景观分档",meta=(DisplayName="远景距离（米）",ClampMin="0.00")) float FarMeters=300.00f;
    /** 向近处返回时的距离缓冲。 */ UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="景观分档",meta=(DisplayName="返回缓冲（米）",ClampMin="0.00")) float ReturnMarginMeters=3.00f;
    /** 首次评估或跨档时触发；不直接销毁、隐藏或卸载宿主。 */ UPROPERTY(BlueprintAssignable,Category="景观分档",meta=(DisplayName="景观档位改变")) FLocalSceneryDetailChanged OnDetailChanged;
    /** 最近一次计算得到的档位。 */ UPROPERTY(Transient,BlueprintReadOnly,Category="景观分档",meta=(DisplayName="当前景观档位")) ELocalSceneryDetail Detail=ELocalSceneryDetail::Near;
    /** 在加载或调整表现距离后重建粗筛边界。 */ void RegisterRenderRange();
    /** 依据最近视点到宿主边界的距离决定档位。 */ virtual void ApplyLocalViews_Implementation(const TArray<FVector>& WorldViews) override;
protected:
    /** 加入本地调度队列。 */ virtual void BeginPlay() override;
    /** 释放调度登记。 */ virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    /** 是否已通知第一次档位。 */ bool Initialized=false;
};
