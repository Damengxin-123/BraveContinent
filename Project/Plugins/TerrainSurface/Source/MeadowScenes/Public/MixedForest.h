#pragma once
#include "MeadowSceneBase.h"
#include "MixedForest.generated.h"

/** 蓝图维护的树种名称及模型。 */
USTRUCT()
struct FMixedTreeSpecies
{
    GENERATED_BODY()
    /** 用于匹配区域配置的持久编号。 */
    UPROPERTY() FGuid Id;
    /** 关卡面板中显示的名称。 */
    UPROPERTY(EditAnywhere, Category="树林", meta=(DisplayName="树种名称")) FString Name;
    /** 用于生成该树种的网格。 */
    UPROPERTY(EditAnywhere, Category="树林", meta=(DisplayName="静态网格模型")) TSoftObjectPtr<UStaticMesh> Mesh;
    /** 保留旧资产中的开关，仅供旧数据反序列化。 */
    UPROPERTY() bool Enabled=true;
    /** 保留旧资产中的独立密度，不作为新建区域的权重。 */
    UPROPERTY() float Rate=1;
};

/** 关卡中单个树种的配置。 */
USTRUCT()
struct FMixedTreeRow
{
    GENERATED_BODY()
    /** 对应蓝图树种编号。 */
    UPROPERTY() FGuid Id;
    /** 随蓝图同步的只读名称。 */
    UPROPERTY(VisibleAnywhere, Category="树林", meta=(DisplayName="树种名称")) FString Name;
    /** 是否显示此树种。 */
    UPROPERTY(EditAnywhere, Category="树林", meta=(DisplayName="启用")) bool Enabled=true;
    /** 参与分配的相对权重；有效占比等于该权重除以所有启用树种的权重之和。 */
    UPROPERTY(EditAnywhere, Category="树林", meta=(DisplayName="占比权重",ClampMin="0",EditCondition="Enabled")) float Rate=1;
};

/** 仅在编辑器生成的多树种景观。 */
UCLASS(Blueprintable,HideCategories=("草坡密度"),meta=(DisplayName="多树种树林"))
class MEADOWSCENES_API AMixedForest : public AMeadowSceneBase
{
    GENERATED_BODY()
public:
    /** 初始化两种常用景观树。 */
    AMixedForest();
    /** 类默认值中的完整树种目录。 */
    UPROPERTY(EditDefaultsOnly,Category="树林",meta=(DisplayName="树种列表",TitleProperty="Name")) TArray<FMixedTreeSpecies> Species;
    /** 区域按稳定编号保存的相对权重与开关。 */
    UPROPERTY(EditInstanceOnly,EditFixedSize,Category="树林",meta=(DisplayName="区域树种",TitleProperty="Name",NoElementDuplicate,EditFixedOrder,NoResetToDefault)) TArray<FMixedTreeRow> Rows;
    /** 可选的居中树冠低模；用于替代远树动态投影，不改变树木外观。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="距离优化",meta=(DisplayName="远景树荫代理模型")) TObjectPtr<UStaticMesh> ShadeProxyMesh;
    /** 相机距实例组最近树根超过此距离时关闭动态投影，零沿用风动档位。 */
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="距离优化",meta=(DisplayName="动态阴影关闭距离（米）",ClampMin="0.00",ForceUnits="m")) float DynamicShadowDistanceMeters=0.00f;
    /** 树林总密度倍率；1.00 对应每 100 平方米 4 株，与树种个数无关。 */
    UPROPERTY(EditAnywhere,Category="树林",meta=(DisplayName="树林总密度（倍率）",ClampMin="0",ClampMax="10")) float ForestDensity=1;
    /** 同步树种列表和关卡配置。 */
    virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
    /** 加载旧关卡时按蓝图目录恢复只读名称，并保留已有权重。 */
    virtual void PostLoad() override;
    /** 按稳定编号同步区域树种行，不修改已烘焙的树木。 */
    void SyncSpeciesRows();
    /** 树种增删和复制时维护编号唯一性。 */
    virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& Event) override;
    /** 先按总密度确定株数，再按启用树种的相对权重分配名额。 */
    virtual void BuildLayout(FMeadowScatter& Layout) const override;
#endif
};
