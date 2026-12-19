#pragma once
#include "LxHingedWindow.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxSource/Systems/SaveSystem/LxItemSaveData.h"
#include "LxPlayerBuilding.generated.h"

/** 农田随结构件保存，以首次浇水的服务器时间推算离线进度。 */
USTRUCT()
struct FLxGardenState
{
    GENERATED_BODY()
    /** 0 空地，1 小麦，2 胡萝卜。 */
    UPROPERTY() int32 Crop=0;
    /** 开始生长时的 UTC 秒数，零表示尚未浇水。 */
    UPROPERTY() int64 WateredAt=0;
    /** 独立版本，拒绝旧菜单和重复提交。 */
    UPROPERTY() int32 Revision=0;
    /** 本季生长所需的秒数。 */
    int32 Duration() const { return Crop==1?300:Crop==2?480:0; }
    /** 使用真实时间而非关卡时间，时钟回拨时不会产生负进度。 */
    int32 Remaining(int64 Now) const
    {
        return WateredAt<=0||Now<=WateredAt?Duration():
            int32(FMath::Max<int64>(0,Duration()-(Now-WateredAt)));
    }
};

/** 地块内的整数米网格记录。 */
USTRUCT(BlueprintType, DisplayName="住宅构件位置")
struct FLxHousePiece
{
    GENERATED_BODY()
    /** 稳定的建筑类型名。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="住宅|构件", DisplayName="构件类型")
    FName Kind;
    /** 本地米坐标。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="住宅|构件", DisplayName="本地米制网格")
    FIntVector Grid = FIntVector::ZeroValue;
    /** 顺时针四分之一圈数。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="住宅|构件", DisplayName="顺时针四分之一圈数")
    int32 Turn = 0;
    /** 仅用于农田，网络显示由农田实例单独同步。 */
    UPROPERTY(NotReplicated) FLxGardenState Garden;
    /** 安装面相对网格原点的高度（米），由服务端确定。 */
    UPROPERTY() float Lift=0.00f;
    /** 屋顶支座的坡向，负一表示不使用支座。 */
    UPROPERTY() int32 Slope=-1;
    /** 当前耐久，负一兼容没有耐久字段的旧存档。 */
    UPROPERTY() int32 Durability=-1;
    /** 灯具开关，初始开启。 */
    UPROPERTY() bool bLightOn=true;
    /** 根据模块类别确定满耐久。 */
    int32 MaxDurability() const;
    /** 在建造网格中占用的格数，零表示普通建筑。 */
    int32 FurnitureWidth() const;
    /** 判断台灯和小型厨具能否自动吸附桌面。 */
    bool CanSitOnTable() const;
};

/** 单块住宅的权威快照。 */
UCLASS()
class ULxHouseSave : public USaveGame
{
    GENERATED_BODY()
public:
    /** 所属角色。 */
    UPROPERTY() FGuid Resident;
    /** 地块原点的世界米坐标。 */
    UPROPERTY() FVector Origin = FVector::ZeroVector;
    /** 按建造顺序记录。 */
    UPROPERTY() TArray<FLxHousePiece> Pieces;
    /** 家庭仓库独立于箱体，损毁后保留。 */
    UPROPERTY() TArray<FLxItemSaveRecord> Storage;
    /** 双副本轮换序号。 */
    UPROPERTY() int32 Revision = 0;
};

/** 地图就绪后恢复全部住宅，包括离线角色的地块。 */
UCLASS()
class ULxHouseWorld : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    /** 首位玩家进入时确定地图与存档目录并恢复。 */
    bool Restore(TSubclassOf<class ALxPlayerBuilding> Type);
    /** 本世界住宅目录。 */
    FString Directory;
    /** 恢复失败时禁止继续覆盖。 */
    bool Ready = false;
};

/** 以左侧为转轴，复用机关交互与复制。 */
UCLASS(meta=(DisplayName="建筑门窗"))
class LXARPG_API ALxBuildingLeaf : public ALxHingedWindow
{
    GENERATED_BODY()
public:
    /** 配套的活动扇。 */
    UPROPERTY(EditDefaultsOnly, Category="建筑", meta=(DisplayName="活动扇"))
    TObjectPtr<class UStaticMesh> Panel;
    /** 使用对应的开关提示。 */
    UPROPERTY(EditDefaultsOnly, Category="建筑", meta=(DisplayName="交互配置"))
    TObjectPtr<class ULxInteractionTreeAsset> Actions;
    /** 更新已有组件，不重建网格。 */
    virtual void OnConstruction(const FTransform& Transform) override;
};

/** 管理一块正方形用地上的正式建筑。 */
UCLASS(Blueprintable, meta=(DisplayName="玩家建筑管理器"))
class LXARPG_API ALxPlayerBuilding : public AActor
{
    GENERATED_BODY()
public:
    /** 创建地块原点。 */
    ALxPlayerBuilding();
    /** 野外袭击和民用塔战斗。 */
    UPROPERTY(VisibleAnywhere,Category="住宅",meta=(DisplayName="野外袭击"))
    TObjectPtr<class ULxHouseRaid> Raid;
    /** 家庭仓库只存在于权威端。 */
    UPROPERTY() TArray<FLxItemSaveRecord> Storage;
    /** 锁定存取来源并持久化整箱内容。 */
    bool SaveStorage(AActor* Chest,const TArray<FLxItemSaveRecord>& Slots);
    /** 保存灯具开关。 */
    bool SaveLight(AActor* Lamp,bool On);
    /** 从本地实例定位建筑记录。 */
    int32 IndexOf(const AActor* Actor) const;
    /** 取得权威端的实例。 */
    AActor* ActorAt(int32 Index) const;
    /** 损伤或踩踏并一并处理失去支撑的构件。 */
    bool DamagePart(int32 Index,int32 Damage,bool Trampled=false);
    /** 将一件建筑恢复到满耐久。 */
    FString Repair(int32 Index);
    /** 吸附地形、桌面或屋顶。 */
    void SnapSurface(FLxHousePiece& P) const;
    /** 计算斜坡支座的变换。 */
    FTransform SeatPose(const FLxHousePiece& P) const;
    /** 只在正式放置及预览时按需加载支座。 */
    static UStaticMesh* TowerSeat();
    /** 所属角色，供客户端定位住宅。 */
    UPROPERTY(Replicated) FGuid Resident;
    /** 同步用于本地预览和拆除定位的网格数据。 */
    UPROPERTY(Replicated) TArray<FLxHousePiece> Pieces;
    /** 修订号防止重复或过期操作。 */
    UPROPERTY(Replicated) int32 Revision = 0;
    /** 注册复制字段。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    /** 查找白名单组件。 */
    UStaticMesh* FindPart(FName Kind) const;
    /** 转换为世界变换。 */
    FTransform PoseOf(const FLxHousePiece& P) const;
    /** 检查支撑、占位和场景障碍物。 */
    FString Check(const FLxHousePiece& P, bool Scene=true) const;
    /** 拆除时保护依赖该部件的结构。 */
    FString Remove(int32 Index);
    /** 服务端处理已校验房主和范围的种植请求。 */
    FString Tend(class ALxGardenBed* Bed, int32 Action, int32 Expected, class ULxCharacterDataTransactionComponent* Bag);
    /** 写入下一版快照。 */
    bool Commit();
    /** 重放存档，不重复写盘。 */
    bool Replay(const ULxHouseSave& Save);
    /** 地块从原点沿局部正轴展开。 */
    UPROPERTY(EditAnywhere, Category="建筑", meta=(DisplayName="边长（米）",ClampMin="1",ClampMax="128"))
    float Side = 16.00f;
    /** 可放置的结构件。 */
    UPROPERTY(EditDefaultsOnly, Category="建筑", meta=(DisplayName="结构件"))
    TArray<TObjectPtr<UStaticMesh>> Parts;
    /** 洞口名称对应的活动扇。 */
    UPROPERTY(EditDefaultsOnly, Category="建筑", meta=(DisplayName="门窗"))
    TMap<FName,TSubclassOf<ALxBuildingLeaf>> Panels;
    /** 按地块局部米坐标吸附并放置，地基顶面为零高。 */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="建筑", meta=(DisplayName="吸附放置", Keywords="建造"))
    AActor* Place(UPARAM(DisplayName="结构件") UStaticMesh* Part, UPARAM(DisplayName="局部坐标（米）") FVector Position, UPARAM(DisplayName="转角") float Angle);
    /** 在已放置的墙洞中安装配套门窗。 */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="建筑", meta=(DisplayName="安装门窗"))
    AActor* Fit(UPARAM(DisplayName="洞墙") AActor* Wall);
private:
    /** 从已验证的记录实例化结构件，供放置和读档共用。 */
    AActor* Install(const FLxHousePiece& P);
    /** 事务性移除一个构件，破坏时允许联动移除失去支撑的部分。 */
    FString Erase(int32 Index,bool Cascade);
    /** 恢复时只做结构校验。 */
    bool Replaying = false;
    /** 本地块的结构实例。 */
    UPROPERTY() TArray<TObjectPtr<AActor>> Built;
    /** 已安装的门窗。 */
    UPROPERTY() TMap<AActor*,AActor*> Fitted;
    /** 地块卸载时清理动态实例。 */
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
};
