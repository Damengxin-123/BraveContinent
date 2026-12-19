#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxManagedAppearanceModule.generated.h"

class ALxBaseCharacter;
class ALxWeaponActor;
class ULxEquipment;
class ULxEquipmentVisualDefinition;
class ULxCharacterAnchorPointComponent;

/** 衣装数据由外部资产转换，运行时只保留弱引用。 */
struct FLxOutfitPiece
{
	/** 装备对应的物品标签。 */
	FGameplayTag Item;
	/** 从属网格索引。 */
	int32 Slot = INDEX_NONE;
	/** 配置持有的网格。 */
	TWeakObjectPtr<USkeletalMesh> Mesh;
	/** 被遮挡的身体材质分区。 */
	TArray<FName> Covers;
};

/** 战斗管理持有的外观实例，武器和衣装使用相同的装备快照。 */
UCLASS(EditInlineNew, DefaultToInstanced, DisplayName="装备与换装外观模块")
class LXARPG_API ULxManagedAppearanceModule : public UObject
{
	GENERATED_BODY()
public:
	/** 绑定角色预先创建的从属网格。 */
	void ConfigureOutfit(const TArray<FLxOutfitPiece>& Pieces, const TArray<TObjectPtr<USkeletalMeshComponent>>& Parts);
	/** 仅更新变化的网格和遮挡分区，预览和游戏共用。 */
	static void ApplyOutfit(USkeletalMeshComponent* Body, const TArray<FLxOutfitPiece>& Pieces,
		const TArray<FGameplayTag>& Items, const TArray<TObjectPtr<USkeletalMeshComponent>>& Parts);
	/** 使用角色世界创建临时武器。 */
	virtual UWorld* GetWorld() const override { return GetOuter() && !HasAnyFlags(RF_ClassDefaultObject) ? GetOuter()->GetWorld() : nullptr; }
	/** 按变化的装备重建对应网格。 */
	void RefreshEquipment();
	/** 回收动态武器和网格。 */
	void Clear();
	/** 按战斗架势切换手持或背负。 */
	UFUNCTION()
	void RefreshWeaponStance(bool bActive);
	/** 获取用于动作对齐的槽位网格。 */
	UStaticMeshComponent* GetSlotMesh(int32 Index) const { return Meshes.FindRef(Index).Get(); }
	/** 取得武器释放点。 */
	ULxCharacterAnchorPointComponent* GetWeaponReleasePoint() const;
	/** 查询法杖尖端位置。 */
	bool TryGetStaffTip(FName TipSocket, FVector& OutLocation) const;
	/** 获取握持配置。 */
	const ULxEquipmentVisualDefinition* GetGripDefinition() const { return Definitions.FindRef(0).Get(); }
	/** 按人形握姿修正握持偏移。 */
	FTransform HumanGrip(const ULxEquipmentVisualDefinition& Definition) const;
private:
	/** 按物品匹配的服装配置。 */
	TArray<FLxOutfitPiece> Outfit;
	/** 角色预建的从属网格，换装时复用。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Garments;
	/** 获取实际承载武器的骨架。 */
	USkeletalMeshComponent* GetVisualBody() const;
	/** 选择左右手挂点。 */
	FName ResolveGripSocket(int32 Index, const ULxEquipmentVisualDefinition& Definition) const;
	/** 由参考骨架计算背负姿态。 */
	FTransform MakeBackCarryTransform(const UStaticMeshComponent& Visual, const ULxEquipmentVisualDefinition& Definition, const FTransform& SpineReference, bool bShield) const;
	/** 创建武器或普通装备网格。 */
	UStaticMeshComponent* CreateSlotVisual(int32 Index, const ULxEquipmentVisualDefinition& Definition, const TSoftObjectPtr<UStaticMesh>& AssetMesh);
public:
    /** 格挡手腕参考方向。 */
    static FQuat GuardHand() { return FRotationMatrix::MakeFromXZ(FVector(-0.53, 0.65, 0.55), -FVector::UpVector).ToQuat(); }
    /** 装备挂点与姿态缓存。 */
    static FQuat ShieldWristCorrection() { return FQuat(0.449, 0.627, -0.175, 0.612).GetNormalized().Inverse() * GuardHand(); }
private:
    /** 槽位网格。 */
    UPROPERTY(Transient) TMap<int32, TObjectPtr<UStaticMeshComponent>> Meshes;
    /** 装备挂点与姿态缓存。 */
    UPROPERTY(Transient) TMap<int32, TObjectPtr<ULxEquipmentVisualDefinition>> Definitions;
    /** 装备挂点与姿态缓存。 */
    UPROPERTY(Transient) TMap<int32, TSoftObjectPtr<UStaticMesh>> AssetMeshes;
    /** 当前角色。 */
    UPROPERTY(Transient) TObjectPtr<ALxBaseCharacter> Character;
    /** 装备生成的武器。 */
    UPROPERTY(Transient) TObjectPtr<ALxWeaponActor> PrimaryWeapon;
    /** 主手物品。 */
    UPROPERTY(Transient) TObjectPtr<ULxEquipment> MainItem;
};
