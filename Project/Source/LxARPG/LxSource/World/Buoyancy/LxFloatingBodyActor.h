#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxFloatingBodyActor.generated.h"

class UStaticMeshComponent;
class ULxBuoyancyComponent;

/** 带单一物理主体的浮动物体基类，蓝图负责外观和浮力点布局。 */
UCLASS(Blueprintable, meta=(DisplayName="可漂浮物体"), HideCategories=(Replication, Input, Actor, Cooking, HLOD, DataLayers))
class LXARPG_API ALxFloatingBodyActor : public AActor
{
    GENERATED_BODY()
public:
    /** 创建物理根网格和通用浮力组件。 */
    ALxFloatingBodyActor();
    /** 开始游戏时应用质量、重心并启用物理模拟。 */
    virtual void BeginPlay() override;
    /** 唯一模拟物理的主体，子组件跟随此根组件。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="漂浮|组件", meta=(DisplayName="物理船体"))
    TObjectPtr<UStaticMeshComponent> PhysicsHull;
    /** 可配置并复用于木箱或木桶的浮力。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="漂浮|组件", meta=(DisplayName="通用浮力"))
    TObjectPtr<ULxBuoyancyComponent> Buoyancy;
    /** 总质量含船楼、载荷等外观部件。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="漂浮", meta=(DisplayName="总质量（千克）", ClampMin="0.01", Delta="0.01"))
    float MassKilograms = 100.00f;
    /** 相对于碰撞计算重心的调整，单位为米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="漂浮", meta=(DisplayName="重心偏移（米）", Units="m", Delta="0.01"))
    FVector CenterOfMassOffsetMeters = FVector::ZeroVector;
};
