#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "LxEquipmentVisualDefinition.generated.h"

class ALxWeaponActor;

/** 装备的交互用途，与背包部位独立，方便扩展其他装备。 */
UENUM(BlueprintType, DisplayName="装备交互用途")
enum class ELxEquipmentUse : uint8
{
    Decoration UMETA(DisplayName="装饰"),
    Staff UMETA(DisplayName="法杖"),
    Melee UMETA(DisplayName="近战武器"),
    Shield UMETA(DisplayName="盾牌")
};

/** 装备的模型、握持和杀伤范围配置；所有编辑长度使用米。 */
UCLASS(BlueprintType, DisplayName="装备持有配置")
class LXARPG_API ULxEquipmentVisualDefinition : public UDataAsset
{
    GENERATED_BODY()
public:
    /** 安装后显示的网格。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|外观", DisplayName="模型")
    TSoftObjectPtr<UStaticMesh> Mesh;
    /** 箭杆贴靠弓把的位置，以模型局部空间的米数配置。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|弓箭", DisplayName="弓身承箭点（米）")
    FVector BowRestMeters = FVector(-0.02, 0.04, 0.06);
    /** 静止弦上箭尾的位置，零为下弦端，一为上弦端。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|弓箭", DisplayName="弦上搭箭点比例", meta=(ClampMin="0.00", ClampMax="1.00"))
    float BowNockRatio = 0.55f;
    /** 可选的主手武器实体；其蓝图定义模型和技能释放点。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|外观", meta=(DisplayName="武器实体类型"))
    TSubclassOf<ALxWeaponActor> WeaponClass;
    /** 决定瞄准、挥击或格挡的交互用途。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|交互", DisplayName="用途")
    ELxEquipmentUse Use = ELxEquipmentUse::Decoration;
    /** 留空时使用主手或副手的默认挂点。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|外观", DisplayName="挂载点")
    FName Socket;
    /** 网格原点相对掌心挂点的位移，单位米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|外观", DisplayName="握持位移（米）")
    FVector OffsetMeters = FVector::ZeroVector;
    /** 网格相对掌心挂点的旋转。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|外观", DisplayName="握持旋转")
    FRotator Rotation = FRotator::ZeroRotator;
    /** 同一资产可用缩放制作不同尺寸装备。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|外观", DisplayName="模型比例")
    FVector Scale = FVector::OneVector;
    /** 收起武器时的自定义骨骼或挂点，留空使用通用背挂。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|收起", DisplayName="收起挂点")
    FName StowedSocket;
    /** 相对于自定义收起挂点的位移，单位米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|收起", DisplayName="收起位移（米）")
    FVector StowedOffsetMeters = FVector::ZeroVector;
    /** 相对于自定义收起挂点的旋转。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|收起", DisplayName="收起旋转")
    FRotator StowedRotation = FRotator::ZeroRotator;
    /** 杀伤面或盾面中心，相对模型原点，单位米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|碰撞", DisplayName="碰撞中心（米）")
    FVector CollisionCenterMeters = FVector::ZeroVector;
    /** 盒体半长，剑只覆盖剑刃，锤只覆盖锤头，单位米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|碰撞", DisplayName="碰撞半长（米）", meta=(ClampMin="0.01"))
    FVector CollisionExtentMeters = FVector(.05, .05, .40);
    /** 允许本装备发起的近战技能；实际技能仍由装备词条授予。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|交互", DisplayName="近战技能", meta=(Categories="物品.技能"))
    TArray<FGameplayTag> MeleeSkills;
    /** 本次原型的固定基础杀伤，后续可替换为词条公式。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备|交互", DisplayName="基础杀伤", meta=(ClampMin="0.0"))
    float Damage = 30.0f;
};
