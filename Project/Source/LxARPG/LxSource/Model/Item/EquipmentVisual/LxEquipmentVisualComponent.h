#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxEquipmentVisualDefinition.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxEquipmentVisualComponent.generated.h"

struct FLxDamageReceiveResult;
class ALxSkillFlowExecution;
class AController;
class ALxBaseCharacter;
class ALxWeaponActor;
class ULxCharacterAnchorPointComponent;
class UBoxComponent;
class UStaticMeshComponent;
class ULxEquipment;
class ULxCharacterEquipmentModule;

/** 监听装备槽，统一维护外观、近战窗口和盾面接触；装备数据仍由原装备模块管理。 */
UCLASS(ClassGroup=("装备"), meta=(BlueprintSpawnableComponent), DisplayName="装备表现与近战组件")
class LXARPG_API ULxEquipmentVisualComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    /** 设置服务器驱动碰撞更新及组件复制。 */
    ULxEquipmentVisualComponent();
    /** 从装备槽刷新模型，仅重建发生变化的部位。 */
    UFUNCTION(BlueprintCallable, Category="装备|外观", DisplayName="刷新装备外观")
    void RefreshEquipment();
    /** 请求使用装备授予的近战技能，空标签时依次使用配置的招式。 */
    UFUNCTION(BlueprintCallable, Category="装备|近战", DisplayName="使用装备近战技能")
    bool Attack(FGameplayTag Skill = FGameplayTag());
    /** 权威端尝试启动一招普攻，返回是否真正占用动作通道。 */
    bool TryStartBasicAttack(FGameplayTag Skill);
    /** 开始按住普攻，由服务端在动作收尾后续招。 */
    bool BeginBasicAttack(FGameplayTag Skill = FGameplayTag());
    /** 停止续招，已启动的动作继续播放。 */
    void EndBasicAttack();
    /** 主手是否装备猎弓。 */
    bool HasBow() const;
    /** 弓弦是否正在蓄力，包含刚按下尚无拉弦幅度的时刻。 */
    bool IsDrawingBow() const { return BowStart >= 0.00; }
    /** 读取当前拉弦进度，零为空弦，一为满弦。 */
    UFUNCTION(BlueprintPure, Category="装备|弓箭", meta=(DisplayName="拉弦幅度"))
    float GetBowDraw() const;
    /** 查询拉弦手应抵达的世界位置。 */
    bool GetBowNock(FVector& Position) const;
    /** 按下或松开魔力箭技能。 */
    UFUNCTION(BlueprintCallable, Category="装备|弓箭", meta=(DisplayName="施放魔力箭"))
    void SetMagicArrowHeld(bool bPressed);
    /** 请求地面后撤，由服务器驱动胶囊位移与动作。 */
    UFUNCTION(BlueprintCallable, Category="角色|运动", meta=(DisplayName="后撤闪避"))
    void Dodge();
    /** 在权威端沿指定世界水平方向发起闪避，复用后撤动作及扫掠位移。 */
    bool TryDodgeInDirection(const FVector& WorldDirection, float TravelSeconds = 0.64f,
        bool bAllowDefensiveRecovery = false, float DistanceMeters = 1.90f);
    /** 面向敌人并沿其垂线侧跳，使用偏好的脱离方向选择左或右。 */
    bool TrySideHop(const FVector& EnemyFacing, const FVector& PreferredExit, float TravelSeconds, float DistanceMeters = 1.90f);
    /** 只取消指定即时战斗指令所拥有的动作。 */
    void CancelInstantAction(FGuid CastId);
    /** 查询后撤或侧跳闪避是否正在执行。 */
    bool IsDodging() const { return LxCharacterMotion::IsDodge(BodyMotion) && ActionId.IsValid(); }
    /** 查询举盾请求是否已被装备组件接受。 */
    bool IsHoldingShield() const { return bBlocking; }
    /** 检查角色能否占用动作通道使用消耗品。 */
    bool CanStartConsumableAction() const;
    /** 在消耗提交后开启使用动作，动作结束时释放占用。 */
    void StartConsumableAction();
    /** 判断空手动作是否可供当前骨架和快捷栏使用。 */
    bool SupportsPunch() const;
    /** 徒手与闪避占用期间互斥施法、攻击和格挡。 */
    bool IsBodyActionBusy() const;
    /** 仅为同一施法编号和同一件主手装备开启判定窗口。 */
    bool OpenWeaponWindow(ALxSkillFlowExecution* Flow, FGuid Cast, FGameplayTag Skill, UObject* Weapon, float Seconds);
    /** 收回指定释放的窗口，正常关闭才触发流程结束分支。 */
    void CloseWeaponWindow(FGuid Cast, bool bCompleted);
    /** 当前主手装备，用于在流程启动时绑定具体实例。 */
    ULxEquipment* GetMainWeapon() const { return MainItem; }
    /** 校验当前窗口是否归指定流程持有。 */
    bool OwnsWeaponWindow(const ALxSkillFlowExecution* Flow) const { return WindowFlow.Get() == Flow; }
    /** 鼠标右键的举盾和松开请求。 */
    UFUNCTION(BlueprintCallable, Category="装备|格挡", DisplayName="设置持盾格挡")
    void SetBlocking(bool bPressed);
    /** 只有主手法杖且没有副手盾牌时允许瞄准。 */
    UFUNCTION(BlueprintPure, Category="装备|交互", DisplayName="允许法杖瞄准")
    bool CanAim() const;
    /** 获取已装备主手武器的施法组件，支持直接读取运行时世界变换。 */
    UFUNCTION(BlueprintPure, Category="装备|施法", meta=(DisplayName="获取武器技能释放点"))
    ULxCharacterAnchorPointComponent* GetWeaponReleasePoint() const;
    /** 获取法杖发射位置，支持专用光束插槽、武器释放点和旧法杖模型。 */
    UFUNCTION(BlueprintPure, Category="装备|法杖", DisplayName="获取杖尖位置")
    bool TryGetStaffTip(FName TipSocket, FVector& OutLocation) const;
    /** 判断当前副手是否装有盾牌。 */
    UFUNCTION(BlueprintPure, Category="装备|交互", DisplayName="装备盾牌")
    bool HasShield() const;
    /** 判断当前主手是否装有近战武器。 */
    UFUNCTION(BlueprintPure, Category="装备|交互", DisplayName="装备近战武器")
    bool HasMeleeWeapon() const;
    /** 供验证和调试读取实际手持网格。 */
    UFUNCTION(BlueprintPure, Category="装备|外观", DisplayName="获取部位模型")
    UStaticMeshComponent* GetSlotMesh(int32 Index) const;
    /** 判断指定招式是否属于本武器的普通攻击连段。 */
    bool IsBasicAttackSkill(FGameplayTag Skill) const;
    /** 读取杀伤窗口是否开启。 */
    UFUNCTION(BlueprintPure, Category="装备|近战", DisplayName="杀伤窗口开启")
    bool IsDamageWindowOpen() const { return bDamageWindow; }
protected:
    /** 在角色各模块完成初始化后绑定装备和动画事件。 */
    virtual void BeginPlay() override;
    /** 清除绑定与临时外观组件。 */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** 骨骼更新后执行连续扫掠，避免快速挥动穿过目标。 */
    virtual void TickComponent(float Delta, ELevelTick Tick, FActorComponentTickFunction* Function) override;
private:
    /** 可复用的上下两段弓弦。 */
    UPROPERTY(Transient)
    TArray<TObjectPtr<UStaticMeshComponent>> BowStrings;
    /** 蓄力时复用的箭矢模型。 */
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> NockedArrow;
    /** 魔力箭使用的发光材质。 */
    UPROPERTY()
    TObjectPtr<UMaterialInterface> MagicArrowMaterial;
    /** 获取当前模型上的两个弦端。 */
    bool GetBowTips(FVector& Upper, FVector& Lower) const;
    /** 更新弓梢到搭箭点的两段弓弦。 */
    void UpdateBowStrings();
    /** 当前拉弦的本地起点，由服务器广播开始与结束。 */
    double BowStart = -1.00;
    /** 当前拉弦是否为魔力箭。 */
    bool bMagicDraw = false;
    /** 快捷栏切换时放下普通箭并停止近战续招。 */
public:
    UFUNCTION(Server, Reliable)
    void ServerCancelHeldAttack();
private:
    /** 权威端接收魔力箭按键。 */
    UFUNCTION(Server, Reliable)
    void ServerMagicArrow(bool bPressed);
    /** 同步各端的手部动作与弓弦。 */
    UFUNCTION(NetMulticast, Reliable)
    void MulticastBowDraw(bool bDrawing, bool bMagic);
    /** 校验动作与资源，在松手时发射。 */
    void HandleBowInput(bool bPressed, bool bMagic, FVector BowDirection = FVector::ZeroVector);
    /** 服务端验证拥有的装备和技能后开始攻击。 */
    UFUNCTION(Server, Reliable)
    void ServerAttack(FGameplayTag Skill);
    /** 同步普攻按下与松开，只有按下时读取招式标签。 */
    UFUNCTION(Server, Reliable)
    void ServerSetBasicAttackHeld(bool bPressed, FGameplayTag Skill, FVector_NetQuantizeNormal BowDirection);
    /** 检查本地是否有可用普攻，并保留武器攻击的预测朝向。 */
    bool PrepareBasicAttack(FGameplayTag Skill);
    /** 在动画和战斗占用释放后，按当前输入启动下一招。 */
    void TryContinueBasicAttack();
    /** 服务端是否收到尚未松开的普攻输入。 */
    bool bBasicAttackHeld = false;
    /** 记录本轮输入的控制器，切换控制权后停止续招。 */
    TWeakObjectPtr<AController> HeldBasicAttackController;
    /** 按住时指定的武器招式，空标签表示使用普攻格。 */
    FGameplayTag HeldBasicAttackSkill;
    /** 服务端验证并发起后撤。 */
    UFUNCTION(Server, Reliable)
    void ServerDodge();
    /** 统一检查动作集、生命、地面和已有战斗占用并启动行为。 */
    bool StartBodyAction(ELxCharacterMotionType Motion);
    /** 在移动约束允许时开启闪避动作并返回位移倍率。 */
    float BeginDirectionalDodge(ELxCharacterMotionType Motion, bool bAllowDefensiveRecovery);
    /** 实际承伤时在空闲动作通道播放反馈。 */
    UFUNCTION()
    void OnBodyDamaged(const FLxDamageReceiveResult& Damage, AActor* Attacker);
    /** 本次出拳使用的拳骨。 */
    FName FistBone() const;
    /** 当前由服务器管理的全身动作。 */
    ELxCharacterMotionType BodyMotion = ELxCharacterMotionType::None;
    /** 下一次空手普攻使用右拳。 */
    bool bRightFistNext = false;
    /** 拳骨扫掠有效期，由动画通知控制。 */
    bool bFistWindow = false;
    /** 当前后撤位移源，用于中断后清理。 */
    uint16 DodgeSource = 0;
    /** 侧跳期间持有的角色朝向引用。 */
    bool bSideHopFacingRequest = false;
    /** 服务端验证盾牌和互斥战斗状态。 */
    UFUNCTION(Server, Reliable)
    void ServerSetBlocking(bool bPressed);
    /** 校验动画来源编号后切换窗口或保持举盾姿势。 */
    void HandleAnimation(const FLxCharacterAnimationEvent& Event);
    /** 结束动作并清理命中记录，正常收尾可保留按住输入。 */
    void StopAction(bool bCancelHeldAttack = true);
    /** 扫掠剑刃或锤头，按目标去重并优先处理实际盾面接触。 */
    void SweepWeapon();
    /** 走现有输出、承伤和生命结算流程。 */
    void ApplyHit(ALxBaseCharacter* Target, bool bBlocked, const FHitResult& Contact, FVector SwingDirection);
    /** 缓存所属角色。 */
    UPROPERTY(Transient) TObjectPtr<ALxBaseCharacter> Character;
    /** 正在监听的装备模块。 */
    UPROPERTY(Transient) TObjectPtr<ULxCharacterEquipmentModule> Equipment;
    /** 按原装备槽索引保存外观，支持未来新增其他部位。 */
    UPROPERTY(Transient) TMap<int32, TObjectPtr<UStaticMeshComponent>> Meshes;
    /** 当前各槽配置，用于避免重复建立模型。 */
    UPROPERTY(Transient) TMap<int32, TObjectPtr<ULxEquipmentVisualDefinition>> Definitions;
    /** 当前各槽独立的资产表模型，切换共享持有配置的装备时也能刷新。 */
    UPROPERTY(Transient) TMap<int32, TSoftObjectPtr<UStaticMesh>> AssetMeshes;
    /** 只在主手装备配置了实体类型时创建，装备复制由同一刷新入口重建外观。 */
    UPROPERTY(Transient) TObjectPtr<ALxWeaponActor> PrimaryWeapon;
    /** 同一件武器在手部与收起挂点之间切换，保留碰撞和释放点组件。 */
    void RefreshWeaponStance();
    /** 返回装备配置或默认左右手挂点。 */
    FName ResolveGripSocket(int32 Index, const ULxEquipmentVisualDefinition& Definition) const;
    /** 按模型长轴布局通用人形的背挂装备。 */
    FTransform MakeBackCarryTransform(const UStaticMeshComponent& Visual, const ULxEquipmentVisualDefinition& Definition,
        const FTransform& SpineReference, bool bShield) const;
    /** 按装备握持变换安装武器实体或普通网格。 */
    UStaticMeshComponent* CreateSlotVisual(int32 Index, const ULxEquipmentVisualDefinition& Definition,
        const TSoftObjectPtr<UStaticMesh>& AssetMesh);
    /** 当前主手装备实例，替换实例也要中止攻击。 */
    UPROPERTY(Transient) TObjectPtr<ULxEquipment> MainItem;
    /** 主手杀伤范围。 */
    UPROPERTY(Transient) TObjectPtr<UBoxComponent> WeaponBox;
    /** 副手有效盾面。 */
    UPROPERTY(Transient) TObjectPtr<UBoxComponent> ShieldBox;
    /** 本次动作的唯一编号，拒绝旧动画通知。 */
    FGuid ActionId;
    /** 当前技能标签。 */
    FGameplayTag ActionSkill;
    /** 每次挥击已处理的目标。 */
    TSet<TWeakObjectPtr<AActor>> HitActors;
    /** 上一帧杀伤盒变换。 */
    FTransform PreviousWeapon;
    /** 动作开始时间，用于异常动画超时保护。 */
    double ActionStart = 0.0;
    /** 使用消耗品动作缺少结束通知时的释放时限。 */
    double ConsumableActionTimeoutSeconds = 0.75;
    /** 连击选择索引。 */
    int32 Combo = 0;
    /** 当前授权扫掠的流程，切换武器或取消施法时立即失效。 */
    TWeakObjectPtr<ALxSkillFlowExecution> WindowFlow;
    /** 绑定窗口的动画播放编号。 */
    FGuid WindowCastId;
    /** 定时关闭的游戏时刻，零表示等待动画通知。 */
    double WindowEndsAt = 0.0;
    /** 防止最后一次扫掠在伤害回调中重复发生。 */
    bool bSweeping = false;
    /** 当前服务器杀伤窗口。 */
    bool bDamageWindow = false;
    /** 是否正在举盾或保持盾牌。 */
    bool bBlocking = false;
    /** 是否正在播放收盾。 */
    bool bLowering = false;
};
