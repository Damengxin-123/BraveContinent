#pragma once

#include "Engine/StaticMeshActor.h"
#include "LxPlayerBuilding.h"
#include "LxGardenBed.generated.h"

class ULxInteractionNode;
class ULxInteractableComponent;
class USphereComponent;

/** 一块农田的同步数据，避免客户端系统时钟干扰倒计时。 */
USTRUCT()
struct FLxGardenView
{
    GENERATED_BODY()

    /** 管理器已提交的作物记录。 */
    UPROPERTY() FLxGardenState State;
    /** 采样时 UTC 秒数减去服务器世界时间。 */
    UPROPERTY() double EpochOffset = 0.00;
    /** 农田在住宅内的格号，便于区分相邻土块。 */
    UPROPERTY() FIntPoint Cell = FIntPoint::ZeroValue;
    /** 零为空地，一为待浇水，二为幼苗，三为生长中，四为成熟。 */
    UPROPERTY() uint8 Stage = 0;
};

/** 放在地基上的一格农田，作物数据由玩家建筑管理器持久保存。 */
UCLASS(meta=(DisplayName="农田土块"), HideCategories=(Physics,Input,Rendering,Networking,Replication))
class LXARPG_API ALxGardenBed : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    /** 初始化单块农田与可复用的作物显示组件。 */
    ALxGardenBed(const FObjectInitializer& Init);
    /** 按管理器提交或恢复的记录同步外观、交互和计时。 */
    void UpdateGarden(const FLxGardenState& State);
    /** 更新入口对话或提交子选项，只有当前菜单节点有效。 */
    bool SelectGardenNode(APawn* Player, ULxInteractionNode* Node);
    /** 空地与成熟地块由入口直接处理。 */
    bool IsDirectEntry() const { return View.Stage==0 || View.Stage==4; }
    /** 返回当前玩家在该地块看到的播种或收获提示。 */
    FText DirectPrompt(APawn* Player) const;
    /** 同步农田视图。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    /** 在各端建立相同位置的可交互范围。 */
    virtual void BeginPlay() override;
    /** 土块移除时停止计时。 */
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    /** 重新采样服务端时间，只有阶段变化时才同步。 */
    void Advance();
    /** 使用服务端快照刷新作物和交互项。 */
    UFUNCTION() void RefreshGarden();
    /** 返回进入当前土块菜单时的进度说明。 */
    FText Describe() const;

    /** 便于客户端独立恢复的完整田块视图。 */
    UPROPERTY(ReplicatedUsing=RefreshGarden) FLxGardenView View;
    /** 独立的无碰撞作物网格。 */
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Plant;
    /** 复用普通玩家交互入口。 */
    UPROPERTY() TObjectPtr<ULxInteractableComponent> Interaction;
    /** 以土块中心为原点的查询球。 */
    UPROPERTY() TObjectPtr<USphereComponent> Range;
    /** 仅服务端正在生长的作物需要计时。 */
    uint64 GrowthTimer = 0;
};
