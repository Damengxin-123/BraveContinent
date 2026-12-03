#pragma once
#include "CoreMinimal.h"
#include "LxSkillUnitActor.h"
#include "LxSource/Model/Skill/DataType/SkillUnit/LxEnergyBeamSpec.h"
#include "LxEnergyBeamUnit.generated.h"

class UStaticMeshComponent;

/** 复制本段的配置与计时基准，客户端本地更新连续的束体和装饰动画。 */
USTRUCT()
struct FLxEnergyBeamState
{
    GENERATED_BODY()
    /** 此次发射独占的段参数。 */
    UPROPERTY() FLxEnergyBeamSpec Spec;
    /** 目标锚点的跟随对象。 */
    UPROPERTY() TObjectPtr<AActor> Target;
    /** 没有可跟随对象时使用的落点。 */
    UPROPERTY() FVector_NetQuantize10 FixedAnchor;
    /** 服务端开始播放的世界时间。 */
    UPROPERTY() double StartTime = 0.00;
    /** 收到完整运行参数后才生成表现。 */
    UPROPERTY() bool bStarted = false;
};

/** 有发射前沿、持续束体和多个同轴装饰层的技能单元。 */
UCLASS(Blueprintable, meta=(DisplayName="能量光束单元"))
class LXARPG_API ALxEnergyBeamUnit : public ALxSkillUnitActor
{
    GENERATED_BODY()
public:
    /** 建立无碰撞的外束、核心与通用命中触发器。 */
    ALxEnergyBeamUnit();
    /** 为本次单元设置锚点并拷贝流程配置。 */
    void Configure(const FLxEnergyBeamSpec& Spec, AActor* Target, const FVector& FixedAnchor);
    /** 启动光束并同步服务端起始时间。 */
    virtual void ActivateSkillUnit_Implementation() override;
    /** 停止或取消时同步收起整组表现。 */
    virtual void StopSkillUnit_Implementation() override;
    /** 取消阶段不再保留已经显示的装饰。 */
    virtual void CancelSkillUnit_Implementation() override;
    /** 更新端点、装饰和服务端周期命中。 */
    virtual void Tick(float DeltaSeconds) override;
    /** 同步每次发射所需的完整配置。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    /** 命中使用沿光束的空间查询。 */
    virtual bool RequiresOverlapEventSources() const override { return false; }
private:
    /** 从共享时间和锚点构建束体与阵面。 */
    void UpdateBeam();
    /** 为装饰层建立本地表现，复用后续帧已有的组件。 */
    void BuildVisuals();
    /** 取得本地释放点、目标头部或最后有效的落点。 */
    FVector ResolveAnchor();
    /** 一次胶囊形空间查询后，将候选角色交给通用命中规则。 */
    void Pulse(const FVector& From, const FVector& To, float Radius);
    /** 客户端收到激活配置后开始本地表现。 */
    UFUNCTION() void OnRep_BeamState();
    /** 本次实例的网络状态。 */
    UPROPERTY(ReplicatedUsing=OnRep_BeamState) FLxEnergyBeamState Beam;
    /** 透明外束。 */
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Shell;
    /** 明亮的细束核心。 */
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
    /** 当前实例的各层阵面。 */
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Ornaments;
    /** 默认的正面朝本地 Z 的阵面。 */
    UPROPERTY() TObjectPtr<UStaticMesh> Plane;
    /** 束体外层材质；留空时使用通用辉光材质。 */
    UPROPERTY(EditDefaultsOnly, Category="光束|表现", meta=(DisplayName="外层辉光材质"))
    TObjectPtr<UMaterialInterface> BeamMaterial;
    /** 带日光曝光补偿的束芯材质。 */
    UPROPERTY() TObjectPtr<UMaterialInterface> CoreMaterial;
    /** 实心束芯的半径占整个光束半径的比例。 */
    UPROPERTY(EditDefaultsOnly, Category="光束|表现", meta=(DisplayName="束芯半径比例", ClampMin="0.01", ClampMax="1.00", Delta="0.01"))
    float CoreRadiusRatio = 0.38f;
    /** 默认透明阵纹材质。 */
    UPROPERTY() TObjectPtr<UMaterialInterface> GlyphMaterial;
    /** 避免重复建模与重复创建动态材质。 */
    bool bVisualsReady = false;
    /** 上一次有效的锚点位置，目标离场后保持落点。 */
    FVector LastAnchor = FVector::ZeroVector;
    /** 已发送的命中脉冲数。 */
    int32 Pulses = 0;
};
