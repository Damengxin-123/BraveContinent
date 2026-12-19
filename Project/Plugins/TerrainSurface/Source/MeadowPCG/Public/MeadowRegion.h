#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PCGSettings.h"
#include "MeadowRegion.generated.h"

class UBoxComponent;
class UPCGComponent;

/** 为每块局部地形草排除面提供唯一弱引用标识，不保存到关卡。 */
UCLASS(Transient, NotBlueprintable)
class UMeadowGroundCoverToken final : public UObject
{
    GENERATED_BODY()
};

/** 由同一原生 PCG 图读取的景观预设。 */
UENUM(BlueprintType,meta=(DisplayName="草坡景观类型"))
enum class EMeadowSceneKind : uint8
{
    Grove UMETA(DisplayName="白桦林下"), Flowers UMETA(DisplayName="坡地花田"), Rocks UMETA(DisplayName="橡树苔石"), Fungi UMETA(DisplayName="林缘菌环")
};

/** 独立设置范围与种子的 PCG 区域；仅显式编辑器操作生成，游戏读取保存的实例。 */
UCLASS(BlueprintType,meta=(DisplayName="草坡景观区域"),hidecategories=(Replication,Networking,Input,Actor,Collision,Physics,Rendering,HLOD,DataLayers))
class MEADOWPCG_API AMeadowRegion : public AActor
{
    GENERATED_BODY()
public:
    /** 初始化静态边界与按需生成的 PCG 组件。 */
    AMeadowRegion();
    /** 供旧版数据和脚本读取的预设标识；具体布局由原生子类实现。 */
    UPROPERTY(BlueprintReadOnly,Category="景观",meta=(DisplayName="兼容预设标识")) EMeadowSceneKind Kind=EMeadowSceneKind::Grove;
    /** 局部区域的水平长度，单位为米。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="景观",meta=(DisplayName="区域长度（米）",ClampMin="6.00",ClampMax="160.00",ForceUnits="m")) float LengthMeters=76.00f;
    /** 局部区域的水平宽度，单位为米。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="景观",meta=(DisplayName="区域宽度（米）",ClampMin="6.00",ClampMax="160.00",ForceUnits="m")) float WidthMeters=52.00f;
    /** 决定同一范围内可复现的布局。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="景观",meta=(DisplayName="随机种子")) int32 LayoutSeed=609403;
    /** 主体植被相对密度。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="草坡密度",meta=(DisplayName="植被密度",ClampMin="0.10",ClampMax="2.00")) float Density=1.00f;
    /** 控制草皮、根部土包和落叶堆的数量。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="草坡密度",meta=(DisplayName="地面细节密度",ClampMin="0.00",ClampMax="2.00")) float DetailDensity=1.00f;
    /** 区域边界预览。 */
    UPROPERTY(VisibleAnywhere,Category="景观",meta=(DisplayName="区域边界")) TObjectPtr<UBoxComponent> RegionBounds;
    /** 由 PCG 管理所有实例及其序列化。 */
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="景观",meta=(DisplayName="景观生成组件")) TObjectPtr<UPCGComponent> Generator;
    /** 在编辑器中刷新本区域，游戏中不会执行。 */
    UFUNCTION(CallInEditor,BlueprintCallable,Category="景观",meta=(DisplayName="重新生成景观")) void RebuildScene();
    /** 拖动或调整大小时只更新边界。 */
    virtual void OnConstruction(const FTransform& Transform) override;
    /** 按保存的实例登记局部底草排除。 */
    virtual void PostRegisterAllComponents() override;
    /** 区域卸载时释放局部排除。 */
    virtual void PostUnregisterAllComponents() override;
private:
    /** 仅记录当前区域的地形草排除标记。 */
    TArray<TStrongObjectPtr<UObject>> Exclusions;
    /** 根据土包和落叶堆的内部覆盖面登记原生排除盒。 */
    UFUNCTION() void UpdateFootprints(UPCGComponent* Component);
    /** 注销本区域原有排除标记。 */
    void ClearFootprints();
};
