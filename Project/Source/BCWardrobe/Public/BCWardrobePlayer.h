#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "BCWardrobePlayer.generated.h"

class ULxItemSlotData;
class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;

/** 外观部位独立于背包格子编号。同部位新衣物会替换旧外观。 */
UENUM(BlueprintType, meta=(DisplayName="衣装部位"))
enum class EBCGarmentSlot : uint8
{
    /** 头饰及帽下发型。 */
    Hat UMETA(DisplayName="头饰"),
    /** 上衣及衣袖。 */
    Top UMETA(DisplayName="上衣"),
    /** 裙装或裤装。 */
    Bottom UMETA(DisplayName="下装"),
    /** 鞋靴与袜子。 */
    Footwear UMETA(DisplayName="鞋袜"),
    /** 腰带和垂饰。 */
    Waist UMETA(DisplayName="腰饰"),
    /** 斜挎包或背饰。 */
    Pack UMETA(DisplayName="背饰"),
    /** 可选手套。 */
    Gloves UMETA(DisplayName="手套"),
    /** 内部组件数量。 */
    Count UMETA(Hidden)
};

/** 一件可穿戴物品在本体型上的显示方式，遮挡按身体的材质槽名指定。 */
USTRUCT(BlueprintType, meta=(DisplayName="衣装方案"))
struct BCWARDROBE_API FBCGarment
{
    GENERATED_BODY()

    /** 使用物品完整标签匹配，避免误用同部位的其他款式。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="衣装", meta=(DisplayName="装备物品", Categories="物品.装备"))
    FGameplayTag Item;

    /** 该件衣服占用的外观部位。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="衣装", meta=(DisplayName="外观部位"))
    EBCGarmentSlot Slot = EBCGarmentSlot::Top;

    /** 共用角色骨架的衣装蒙皮。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="衣装", meta=(DisplayName="衣装网格"))
    TObjectPtr<USkeletalMesh> Mesh;

    /** 仅在本件已经显示时才遮挡，允许不同衣物覆盖同一分区。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="衣装", meta=(DisplayName="遮挡分区"))
    TArray<FName> Covers;
};

/** 单个人体规格对应一份衣装表。增加款式只需增加条目和对应的装备物品。 */
UCLASS(BlueprintType, meta=(DisplayName="分区衣装配置"))
class BCWARDROBE_API UBCWardrobeSet : public UDataAsset
{
    GENERATED_BODY()

public:
    /** 含头发和贴身底衣的完整分区身体。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="形象", meta=(DisplayName="分区身体"))
    TObjectPtr<USkeletalMesh> Body;

    /** 新建角色默认穿戴的物品。旧存档恢复时由真实装备列表接管。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="形象", meta=(DisplayName="初始穿戴", Categories="物品.装备"))
    TArray<FGameplayTag> InitialOutfit;

    /** 可用衣装及遮挡关系。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="形象", meta=(DisplayName="衣装列表", TitleProperty="Item"))
    TArray<FBCGarment> Garments;

    /** 未设置动作图时用于角色站立的动画。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作", meta=(DisplayName="待机动作"))
    TObjectPtr<UAnimSequence> Idle;

    /** 未设置动作图时用于移动的循环动画。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动作", meta=(DisplayName="步行动作"))
    TObjectPtr<UAnimSequence> Walk;
};

/** 复用 Lx 玩家、存档和装备事务。骨架姿态共享，分区显隐完全由每个角色自己的装备集合计算。 */
UCLASS(Blueprintable, meta=(DisplayName="分区换装玩家"), HideCategories=(LOD, HLOD, Cooking, DataLayers))
class BCWARDROBE_API ABCWardrobePlayer : public ALxPlayerCharacter
{
    GENERATED_BODY()

public:
    /** 创建可复用的衣装显示组件。 */
    ABCWardrobePlayer();

    /** 在预览和构造时显示初始外观。 */
    virtual void OnConstruction(const FTransform& Transform) override;

    /** 初始化后开始监听权威装备和客户端快照。 */
    virtual void InitialCharacterInformation() override;


    /** 结束游戏时清除运行标识。 */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    /** 只读回实际装备，重复调用不会派发物品或重复创建组件。 */
    UFUNCTION(BlueprintCallable, Category="角色|换装", meta=(DisplayName="按当前装备刷新外观"))
    void RefreshWardrobe();

    /** 供换装预览和试衣界面使用。传入空列表可检查底衣，预览不会修改装备数据。 */
    UFUNCTION(BlueprintCallable, Category="角色|换装", meta=(DisplayName="预览衣装组合"))
    void PreviewOutfit(const TArray<FGameplayTag>& Items);

    /** 在外观组件上查询分区的最终显示状态。 */
    UFUNCTION(BlueprintPure, Category="角色|换装", meta=(DisplayName="身体分区是否可见"))
    bool IsBodyRegionVisible(FName Region) const;

    /** 获取某一部位正在显示的网格。 */
    UFUNCTION(BlueprintPure, Category="角色|换装", meta=(DisplayName="获取衣装网格"))
    USkeletalMesh* GetGarmentMesh(EBCGarmentSlot Slot) const;

    /** 可由不同种族或体型的玩家子类指定一份配置。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|换装", meta=(DisplayName="衣装配置"))
    TObjectPtr<UBCWardrobeSet> Wardrobe;

protected:
    /** 仅初始化新角色的真实装备，存档仍走框架原有覆盖与同步逻辑。 */
    virtual void InitializeDefaultGameplayContent() override;

private:


    /** 每个部位预留一个从属网格，换装时复用组件。 */
    UPROPERTY()
    TArray<TObjectPtr<USkeletalMeshComponent>> Parts;

    /** 控制初始发放和重复初始化。 */
    bool bStartedOutfit = false;

    /** 实际装备接管后不再用预览覆盖。 */
    bool bEquipmentReady = false;
};
