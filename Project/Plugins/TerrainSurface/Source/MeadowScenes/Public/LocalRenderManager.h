#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"
#include "LocalRenderManager.generated.h"

class USceneComponent;

/** 供本地世界分帧调度的景观策略接口。 */
UINTERFACE(BlueprintType,meta=(DisplayName="本地景观策略"))
class MEADOWSCENES_API ULocalRenderPolicy : public UInterface { GENERATED_BODY() };
class MEADOWSCENES_API ILocalRenderPolicy
{
    GENERATED_BODY()
public:
    /** 根据本帧所有有效视点的世界坐标更新本对象的表现，不修改玩法状态。 */
    UFUNCTION(BlueprintNativeEvent,Category="本地渲染",meta=(DisplayName="更新本地景观表现")) void ApplyLocalViews(const TArray<FVector>& WorldViews);
};

/** 每个游戏世界独立的渲染调度器；只服务本机视点。 */
UCLASS(BlueprintType,meta=(DisplayName="本地渲染管理器"))
class MEADOWSCENES_API ULocalRenderManager final : public UTickableWorldSubsystem, public IWorldPartitionStreamingSourceProvider
{
    GENERATED_BODY()
public:
    /** 获取指定对象所在游戏世界的本地渲染管理器。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="获取本地渲染管理器",WorldContext="Context")) static ULocalRenderManager* GetForWorld(const UObject* Context);
    /** 将实现景观策略接口的本世界对象加入轮询，重复注册不会增加频率。 */
    UFUNCTION(BlueprintCallable,Category="本地渲染",meta=(DisplayName="注册景观策略")) void RegisterPolicy(UObject* Object);
    /** 静态景观登记其世界边界及最远切换距离；边界或调参后可再次调用。 */
    void RegisterSpatialPolicy(UObject* Object,AActor* Owner,const FBox& WorldBounds,double MaxMeters);
    /** 刷新已登记对象；蓝图改动边界或档位后调用，重新获取其空间范围。 */
    UFUNCTION(BlueprintCallable,Category="本地渲染",meta=(DisplayName="刷新景观区块")) void RefreshPolicy(UObject* Object);
    /** 返回已加载的有效 Actor 空间索引条数。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="已索引场景对象数")) int32 GetIndexedActorCount() const {return Actors.Num();}
    /** 返回当前至少含一个 Actor 的大区块数。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="已加载渲染区块数")) int32 GetBlockCount() const {return ActorCounts.Num();}
    /** 返回已稳定留在远景档的策略数。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="留存远景策略数")) int32 GetRetainedCount() const {return Sleeping.Num();}
    /** 在游戏世界初始化完毕后建立已加载关卡的坐标索引。 */
    virtual void OnWorldBeginPlay(UWorld& World) override;
    /** 停止调度指定对象。 */
    UFUNCTION(BlueprintCallable,Category="本地渲染",meta=(DisplayName="注销景观策略")) void UnregisterPolicy(UObject* Object);
    /** 在额外镜头启用时登记它，按需同时请求原生世界分区加载。 */
    UFUNCTION(BlueprintCallable,Category="本地渲染",meta=(DisplayName="注册额外观察点")) void RegisterObserver(USceneComponent* Observer,bool bStreamCells=false);
    /** 额外镜头停用时撤销观察与加载请求。 */
    UFUNCTION(BlueprintCallable,Category="本地渲染",meta=(DisplayName="注销额外观察点")) void UnregisterObserver(USceneComponent* Observer);
    /** 读取最近一次采样的有效观察点数量。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="有效观察点数")) int32 GetViewCount() const {return Views.Num();}
    /** 当前注册的策略对象数量。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="已注册策略数")) int32 GetPolicyCount() const {return Registered.Num();}
    /** 最近一帧实际执行的策略数。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="本帧策略数")) int32 GetLastDispatchCount() const {return LastCount;}
    /** 只在游戏和游戏预览世界创建。 */
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
    /** 专用服务器不创建本地渲染管理器。 */
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    /** 等待初始视点的分区就绪，并在首次允许绘制前应用已加载对象的表现策略。 */
    bool PrepareFirstWorldDraw();
    /** 读取本世界是否已经通过首帧分块检查。 */
    UFUNCTION(BlueprintPure,Category="本地渲染",meta=(DisplayName="首帧分块已就绪")) bool IsFirstGridReady() const {return FirstGridReady;}
    /** 登记附加流送源提供者。 */
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    /** 清除弱引用和世界分区登记。 */
    virtual void Deinitialize() override;
    /** 每帧只采样一次观察点，并按预算轮询一部分景观。 */
    virtual void Tick(float DeltaSeconds) override;
    /** 为引擎性能统计提供独立计时项。 */
    virtual TStatId GetStatId() const override;
    /** 仅为明确请求预加载的额外观察点提供激活源。 */
    virtual bool GetStreamingSources(TArray<FWorldPartitionStreamingSource>& Out) const override;
    /** 返回世界分区流送源提供者归属。 */
    virtual const UObject* GetStreamingSourceOwner() const override {return this;}
private:
    /** 游戏世界是否已走完加载阶段的首次 Actor 扫描。 */ bool InitialScanDone=false;
    /** 指定主关卡的首帧策略是否已全部应用。 */ bool FirstGridReady=false;
    /** 重采当前本机镜头和额外视点，不会扫描全部场景对象。 */ void CollectViews();
    /** 应用单个对象的档位；返回是否调用了有效策略。 */ bool ApplyPolicy(TWeakObjectPtr<UObject> Key);
    /** 单个已加载 Actor 的平面区块坐标和根组件监听。 */
    struct FActorEntry
    {
        /** Actor 锚点所在格。 */ FIntPoint Key=FIntPoint::ZeroValue;
        /** 被监听的根组件。 */ TWeakObjectPtr<USceneComponent> Root;
        /** 变换监听句柄。 */ FDelegateHandle Handle;
        /** 此 Actor 的空间策略。 */ TArray<TWeakObjectPtr<UObject>> Members;
    };
    /** 单个策略的空间归属。 */
    struct FSpatialEntry
    {
        /** 当前归属格。 */ FIntPoint Key=FIntPoint::ZeroValue;
        /** 宿主弱引用。 */ TWeakObjectPtr<AActor> Owner;
        /** 需精查的世界空间包围盒，已包括档位距离。 */ FBox Reach=FBox(ForceInit);
        /** 是否为普通静态网格的区块级自动 LOD。 */ bool AutoMesh=false;
        /** 自动策略启动前的最低细节等级。 */ int32 OriginalLOD=0;
    };
    /** 仅为含策略的格子保留细查范围。 */
    struct FPolicyBlock
    {
        /** 格中策略。 */ TArray<TWeakObjectPtr<UObject>> Members;
        /** 全部成员的扩展范围并集。 */ FBox Reach=FBox(ForceInit);
        /** 上一次判定是否需近景更新。 */ bool Near=false;
    };
    /** 已加载 Actor 的弱引用索引。 */ TMap<TWeakObjectPtr<AActor>,FActorEntry> Actors;
    /** 各格实际 Actor 数量。 */ TMap<FIntPoint,int32> ActorCounts;
    /** 所有手动及自动策略。 */ TSet<TWeakObjectPtr<UObject>> Registered;
    /** 边界明确且可留存远景的对象。 */ TMap<TWeakObjectPtr<UObject>,FSpatialEntry> Spatial;
    /** 活跃或待切换的渲染区块。 */ TMap<FIntPoint,FPolicyBlock> Blocks;
    /** 已应用远景且无须重复调用的对象。 */ TSet<TWeakObjectPtr<UObject>> Sleeping;
    /** 移动或注册时需重新检查的空间对象。 */ TSet<TWeakObjectPtr<AActor>> DirtyActors;
    /** 拥有当前镜头的区块。 */ TArray<FIntPoint> CameraCells;
    /** 跨格、策略变化时请求重新粗筛。 */ bool GridDirty=true;
    /** 上次全局画质开关签名。 */ uint32 QualityKey=0;
    /** 世界生命周期监听。 */ FDelegateHandle Spawned,Destroyed,LevelAdded,LevelRemoved;
    /** 登记 Actor 并监听后续跨格。 */ void Track(AActor* Actor);
    /** 解除 Actor 的所有弱登记。 */ void Forget(AActor* Actor);
    /** 监听流入关卡。 */ void OnLevelIn(ULevel* Level,UWorld* World);
    /** 监听流出关卡。 */ void OnLevelOut(ULevel* Level,UWorld* World);
    /** 延迟到下一帧更新变化对象。 */ void RootMoved(USceneComponent* Root,EUpdateTransformFlags Flags,ETeleportType Teleport);
    /** 修正更换根组件后的监听。 */ UFUNCTION() void RootChanged(USceneComponent* Root,bool bIsRoot);
    /** 精查队列的下标，用于常数时间增删。 */ TMap<TWeakObjectPtr<UObject>,int32> Slots;
    /** 新进入近景区的优先请求。 */ TArray<TWeakObjectPtr<UObject>> Wake;
    /** 已经排入优先请求的对象。 */ TSet<TWeakObjectPtr<UObject>> InWake;
    /** 尚无根组件的 Actor；低频检查其延迟创建的根。 */ TSet<TWeakObjectPtr<AActor>> Rootless;
    /** 下次检查延迟根组件之前的剩余秒数。 */ float RepairDelay=0.50f;
    /** 保证策略只进入调度队列一次。 */ void Enqueue(TWeakObjectPtr<UObject> Object);
    /** 仅从精查队列移除，不影响索引或渲染状态。 */ void Dequeue(TWeakObjectPtr<UObject> Object);
    /** 更新相机区块和远近状态，远区块只切换一次。 */ void UpdateGrid();
    /** 回收空间记录并更新区块边界。 */ void RemoveSpatial(TWeakObjectPtr<UObject> Object);
    /** 收集普通静态网格的默认粗分策略。 */ void TrackMesh(AActor* Actor);
    /** 本世界注册的策略对象，不阻止分区释放。 */ TArray<TWeakObjectPtr<UObject>> Policies;
    /** 附加视点及其是否参与世界分区加载。 */ TMap<TWeakObjectPtr<USceneComponent>,bool> Observers;
    /** 所有本地玩家最终镜头与附加观察点的位置。 */ TArray<FVector> Views;
    /** 轮询游标。 */ int32 Cursor=0;
    /** 分数累积以匹配目标刷新周期。 */ double Credit=0.;
    /** 上帧执行的策略数。 */ int32 LastCount=0;
};
