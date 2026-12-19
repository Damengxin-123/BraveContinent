#pragma once

#include "Engine/StaticMeshActor.h"
#include "LxRestSeat.h"
#include "LxHouseFurniture.generated.h"

class ALxPlayerBuilding;
class ALxHouseChest;
class ULxWarehouseInteractionComponent;
class ULxItemSlotData;
enum class ELxItemSlotDropResult : uint8;

/** 家具的生成、交互资格及存档入口。 */
namespace LxHouseFurniture
{
    /** 判断该网格是否有家具交互。 */
    bool Handles(FName Kind);
    /** 生成带交互的家具，并从管理器恢复内容。 */
    AActor* Spawn(ALxPlayerBuilding* Building, UStaticMesh* Part, const FTransform& Pose, bool bOn=true);
    /** 检查仓库和灯是否属于当前角色；其他交互对象不受影响。 */
    bool CanUse(const AActor* Object, const APawn* Player);
    /** 获取容器对应的住宅箱子。 */
    ALxHouseChest* ChestOf(UObject* Container);
    /** 通过已登记的真实槽位识别交易另一端的背包角色。 */
    APawn* ResolveStoragePlayer(UObject* Container);
    /** 在通知玩家前保存箱内物品，失败由事务恢复原物品。 */
    bool CommitStorage(UObject* Source, UObject* Target);
    /** 单格拖动复用整堆安全转移，并允许两格整体交换。 */
    ELxItemSlotDropResult Move(ULxItemSlotData* Source, ULxItemSlotData* Target);
}

/** 复用角色休息流程，按模型调整座面和坐下方向。 */
UCLASS(meta=(DisplayName="住宅座位"))
class LXARPG_API ALxHouseSeat : public ALxRestSeat
{
    GENERATED_BODY()
public:
    /** 读取项目统一的坐姿动画与休息界面。 */
    virtual void PostInitializeComponents() override;
    /** 更新座面与可见网格。 */
    UFUNCTION() void RefreshSeat();
    /** 同步家具外观。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    /** 椅子、长凳或床。 */
    UPROPERTY(ReplicatedUsing=RefreshSeat) TObjectPtr<UStaticMesh> Part;
};

/** 只向房主提供仓库交互和库存快照。 */
UCLASS(meta=(DisplayName="住宅储物箱"), HideCategories=(Physics,Input,Rendering,Networking,Replication))
class LXARPG_API ALxHouseChest : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    /** 创建家庭仓库交互树。 */
    ALxHouseChest(const FObjectInitializer& Init);
    /** 在首次运行和重建时装载原有库存。 */
    bool Restore();
    /** 获取当前有效的仓库模块。 */
    ULxWarehouseInteractionComponent* Warehouse() const;
private:
    /** 用于交互菜单与服务器范围检查。 */
    UPROPERTY() TObjectPtr<ULxInteractableComponent> Interaction;
};

/** 开关机关控制的暖色灯。 */
UCLASS(meta=(DisplayName="住宅灯具"), HideCategories=(Physics,Input,Rendering,Networking,Replication))
class LXARPG_API ALxHouseLamp : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    /** 初始化光源与机关交互。 */
    ALxHouseLamp(const FObjectInitializer& Init);
    /** 订阅机关状态和网络绑定完成事件。 */
    virtual void BeginPlay() override;
    /** 恢复已保存的灯光状态。 */
    void Restore(bool bOn);
    /** 开关前保存状态，失败则维持原状。 */
    bool SaveSwitch(bool bOn);
    /** 同步使用的灯具。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    /** 对应的室内或庭院灯网格。 */
    UPROPERTY(ReplicatedUsing=RefreshLamp) TObjectPtr<UStaticMesh> Part;
private:
    /** 同步灯罩自发光和点光源。 */
    UFUNCTION() void RefreshLamp();
    /** 提供开灯、关灯菜单。 */
    UPROPERTY() TObjectPtr<ULxInteractableComponent> Interaction;
    /** 局部暖光。 */
    UPROPERTY() TObjectPtr<class UPointLightComponent> Light;
    /** 复用灯罩材质实例。 */
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Glow;
};
