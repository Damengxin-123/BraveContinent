#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "LxAnimNode_ActionFlow.h"
#include "LxAnimNode_EquipmentGrip.generated.h"

class UAnimSequence;

/** 握持姿势只覆盖持械手臂及手指，不改变腿部运动。 */
UENUM(BlueprintType, DisplayName="持械姿势部位")
enum class ELxGripRegion : uint8
{
    RightArm UMETA(DisplayName="右臂待势"),
    LeftArm UMETA(DisplayName="左臂持盾"),
    RightFingers UMETA(DisplayName="右手握持"),
    LeftFingers UMETA(DisplayName="左手握持")
};

/** 单根骨骼的固定握持局部旋转。 */
USTRUCT(BlueprintType, DisplayName="持械骨骼姿势")
struct LXARPG_API FLxEquipmentGripBone
{
    GENERATED_BODY()
    /** 在当前骨架中解析的骨骼名称。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="持械", DisplayName="骨骼") FName Bone;
    /** 局部旋转保持骨长及原动画平移不变。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="持械", DisplayName="局部旋转") FQuat Rotation = FQuat::Identity;
    /** 决定随装备或动作渐变的分组。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="持械", DisplayName="部位") ELxGripRegion Region = ELxGripRegion::RightArm;
    /** 当前 LOD 的骨骼索引缓存，不写入资产。 */
    FBoneReference CachedBone;
};

/** 最终姿势上的握持修正：持械时手指持续闭合，非攻击时使用抬起的持械待势。 */
USTRUCT(BlueprintInternalUseOnly, meta=(DisplayName="装备握持修正"))
struct LXARPG_API FLxAnimNode_EquipmentGrip : public FLxAnimNode_ActionSource
{
    GENERATED_BODY()
    /** 已完成移动和技能混合的姿势。 */
    UPROPERTY(EditAnywhere, Category="持械", DisplayName="输入姿势") FPoseLink Source;
    /** 按骨架配置握持旋转，可复用同一骨架的所有装备。 */
    UPROPERTY(EditAnywhere, Category="持械", meta=(DisplayName="握持骨骼", NeverAsPin)) TArray<FLxEquipmentGripBone> Bones;
    /** 双手武器使用的持械待势和闭合手型，与单手配置使用相同骨骼顺序。 */
    UPROPERTY(EditAnywhere, Category="持械", meta=(DisplayName="双手握持骨骼", NeverAsPin)) TArray<FLxEquipmentGripBone> TwoHandBones;
    /** 左手腕在右手局部坐标中的目标位置，单位米，用于混合后保持双手贴柄。 */
    /** 游戏线程采样的搭箭点，转换到骨架组件空间供动画线程使用。 */
    TOptional<FVector> BowNock;
    UPROPERTY(EditAnywhere, Category="持械", meta=(DisplayName="双手握柄间距（米）", NeverAsPin)) FVector SupportOffsetMeters = FVector::ZeroVector;
    /** 左手相对于右手的握柄朝向。 */
    UPROPERTY(EditAnywhere, Category="持械", meta=(DisplayName="左手握柄朝向", NeverAsPin)) FRotator SupportRotation = FRotator::ZeroRotator;
    /** 装备和动作切换的渐变时间，单位秒。 */
    UPROPERTY(EditAnywhere, Category="持械", meta=(DisplayName="衔接时间（秒）", ClampMin="0.01", NeverAsPin)) float BlendSeconds = 0.16f;
    /** 基础层持续保留持械待势，由后续技能分层与过渡堆栈统一混合。 */
    UPROPERTY(EditAnywhere, Category="持械", meta=(DisplayName="基础持械层", NeverAsPin)) bool bBaseCarry = false;
    /** 透传基础动作标识，保留移动档位切换的过渡检测。 */
    virtual FLxActionPoseState GetActionState() const override;
    /** 初始化姿势链及实例私有权重。 */
    virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
    /** 根据当前骨架和 LOD 缓存索引。 */
    virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
    /** 游戏线程读取装备与动作，工作线程不访问角色组件。 */
    virtual void PreUpdate(const UAnimInstance* Instance) override;
    /** 请求游戏线程快照。 */
    virtual bool HasPreUpdate() const override { return true; }
    /** 推进原动画，并平滑更新持械权重。 */
    virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
    /** 只修正指定骨骼的局部旋转，保持下半身和根运动。 */
    virtual void Evaluate_AnyThread(FPoseContext& Output) override;
private:
    /** 首次使用姿势或动作集变化时，从同骨架动画读取首帧手臂与手指旋转。 */
    void CacheUnarmedGuard(const UAnimSequence* Sequence);
    /** 最近采样的徒手起势动画，切换动作集时更新。 */
    TWeakObjectPtr<const UAnimSequence> CachedUnarmedGuard;
    /** 与握持骨骼顺序一致的徒手局部旋转。 */
    TArray<TOptional<FQuat>> UnarmedGuardRotations;
    /** 当前是否需要举拳架势，仅在基础持械层应用。 */
    bool bUnarmedGuard = false;
    /** 举拳架势的平滑权重。 */
    float UnarmedGuardWeight = 0.00f;
    /** 在最终混合姿势上约束左臂，使左手跟随右手中的双手武器。 */
    void SolveSupportHand(FPoseContext& Output);
    /** 当前骨架中用于左臂双骨求解与右手目标采样的索引。 */
    FBoneReference SupportUpper, SupportLower, SupportHand, WeaponHand;
    /** 游戏线程采集的双手武器状态与连续切换权重。 */
    bool bTwoHanded = false;
    /** 双手待势和握柄约束的平滑权重。 */
    float TwoHandWeight = 0.0f;
    /** 当前实例中连接的基础动作源。 */
    FLxAnimNode_ActionSource* ActionSource = nullptr;
    /** 四个部位的目标权重，仅在游戏线程采集。 */
    float Targets[4] = {};
    /** 当前连续的混合权重。 */
    float Weights[4] = {};
};
