#pragma once
#include "LxPlayerBuilding.h"
#include "Components/ActorComponent.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxHouseControl.generated.h"

/** 控制器所属的建造入口与权威请求。 */
UCLASS(meta=(DisplayName="住宅建造"))
class ULxHouseControl : public UActorComponent
{
    GENERATED_BODY()
public:
    /** 开启控制器同步。 */
    ULxHouseControl();
    /** 打开当前玩家的播种窗口，保留场景操作。 */
    UFUNCTION(BlueprintCallable,Category="家园|种植",meta=(DisplayName="打开播种窗口"))
    void OpenSeeds();
    /** 关闭播种窗口并清理选择。 */
    UFUNCTION(BlueprintCallable,Category="家园|种植",meta=(DisplayName="关闭播种窗口"))
    void CloseSeeds();
    /** 按背包中实际物品获取种子。 */
    class ULxItemBase* FindSeed(int32 Crop) const;
    /** 当前玩家在播种窗口选择的作物编号。 */
    int32 SelectedSeed = 0;
    /** 左侧播种窗口，仅属于本地玩家。 */
    TSharedPtr<class SWidget> SeedPanel;
    /** 打开窗口前的光标状态。 */
    bool SeedHadCursor = false;
    /** 定位当前角色的住宅。 */
    ALxPlayerBuilding* Home() const;
    /** 选址或进入建造面板。 */
    UFUNCTION(BlueprintCallable,Category="建造",meta=(DisplayName="打开建造"))
    void Open(UPARAM(DisplayName="使用地契") bool Claim);
    /** 服务端复验选址和地契。 */
    UFUNCTION(Server,Reliable) void ServerClaim(FVector Center);
    /** 服务端复验版本、位置和归属。 */
    UFUNCTION(Server,Reliable) void ServerEdit(FLxHousePiece Piece,int32 RemoveIndex,int32 Revision,bool Repair=false);
    /** 服务端复验当前角色、土块归属、交互范围和作物版本。 */
    UFUNCTION(Server,Reliable) void ServerGarden(class ALxGardenBed* Bed,int32 Action,int32 Revision);
    /** 操作结果显示在玩家的本地系统消息中。 */
    UFUNCTION(Client,Reliable) void ClientHouseNotice(const FString& Message);
    /** 向房主反馈操作结果。 */
    UFUNCTION(Client,Reliable) void ClientResult(const FString& Message);
    /** 恢复地图并监听本地快捷键。 */
    virtual void TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Fn) override;
    /** 卸载时移除面板。 */
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    /** 本地建造面板。 */
    UPROPERTY(Transient) TObjectPtr<class ULxHousePanel> Panel;
    /** 限制服务端高频写盘。 */
    double NextRequest=0;
    /** 地图只需初始化一次。 */
    bool Started=false;
};

/** 蓝图负责布局，原生类负责预览和输入。 */
UCLASS(Blueprintable,meta=(DisplayName="住宅建造面板"))
class ULxHousePanel : public ULxScreenWidget
{
    GENERATED_BODY()
public:
    /** 发起操作的玩家控制器组件。 */
    UPROPERTY() TObjectPtr<ULxHouseControl> Control;
    /** 显示服务端反馈。 */
    void Report(const FString& Message);
    /** 提供给蓝图的操作结果。 */
    UFUNCTION(BlueprintImplementableEvent,Category="建造",meta=(DisplayName="收到建造结果"))
    void OnResult(const FString& Message);
    /** 退出并还原输入。 */
    UFUNCTION(BlueprintCallable,Category="建造",meta=(DisplayName="退出建造")) void Close();
#if WITH_EDITOR
    /** 生成初始布局到蓝图资源，运行时不改写布局。 */
    UFUNCTION(BlueprintCallable,Category="建造",meta=(DisplayName="初始化建造布局"))
    static bool MakeLayout(UObject* Asset);
#endif
protected:
    /** 绑定面板按钮。 */
    virtual void NativeConstruct() override;
    /** 释放临时预览。 */
    virtual void NativeDestruct() override;
    /** 更新鼠标投影。 */
    virtual void NativeTick(const FGeometry& Geometry,float Delta) override;
    /** 单击锁定，右键取消。 */
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event) override;
    /** 旋转、确认和退出快捷键。 */
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override;
private:
    /** 转动四分之一圈。 */
    UFUNCTION() void Rotate();
    /** 确认已锁定的位置。 */
    UFUNCTION() void Confirm();
    /** 重新选择位置。 */
    UFUNCTION() void ResetTarget();
    /** 同步选择项和可见预览。 */
    void Refresh();
    /** 本地无碰撞预览及地块边框。 */
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Ghosts;
    /** 当前候选构件。 */
    FLxHousePiece Target;
    /** 地块中心。 */
    FVector Center=FVector::ZeroVector;
    /** 随预览锁定的拆除索引和修订号。 */
    int32 Removal=-1, Version=-1;
    /** 当前选择。 */
    FString Selection;
    /** 预览状态。 */
    bool Locked=false, Valid=false, Pending=false, Listed=false;
    /** 更新间隔。 */
    float Elapsed=0;
    /** 临时俯视相机和原视角。 */
    UPROPERTY() TObjectPtr<class ACameraActor> Camera;
    TWeakObjectPtr<AActor> OriginalView;
    /** 进入时的鼠标状态。 */
    bool HadCursor=false;
    /** 仅房主的建造视角隐藏屋顶，碰撞及其他玩家不受影响。 */
    void SetInterior(bool Enabled);
    /** 本面板临时隐藏的屋顶和塔。 */
    TArray<TWeakObjectPtr<AActor>> Covered;
    /** 屋顶隐藏时使用的住宅版本。 */
    int32 InteriorVersion=INDEX_NONE;
};
