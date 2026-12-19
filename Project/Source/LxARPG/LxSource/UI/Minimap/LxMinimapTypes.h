#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestRuntimeData.h"
#include "LxMinimapTypes.generated.h"

class UTexture2D;

/** 小地图标记的业务类别，决定默认形状与配色。 */
UENUM(BlueprintType, meta=(DisplayName="小地图标记类别"))
enum class ELxMinimapMarkerType : uint8
{
    Place UMETA(DisplayName="固定地点"),
    QuestTarget UMETA(DisplayName="任务目标")
};

/** 底图、组件和蓝图接口共用的标记数据；所有世界位置均为米。 */
USTRUCT(BlueprintType, meta=(DisplayName="小地图标记"))
struct LXARPG_API FLxMinimapMarker
{
    GENERATED_BODY()

    /** 在同一来源内唯一的标记名称，用于更新及删除。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="标记ID"))
    FName MarkerId;

    /** 地点或任务目标的说明。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="名称"))
    FText Label;

    /** 标记显示类别。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="类别"))
    ELxMinimapMarkerType Type = ELxMinimapMarkerType::Place;

    /** 世界位置，统一以米填写；组件标记自动跟随所属对象。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="世界位置（米）", Units="m", Delta="0.01"))
    FVector LocationMeters = FVector::ZeroVector;

    /** 可选图标；留空时使用地点菱形或金色任务菱形。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="图标"))
    TObjectPtr<UTexture2D> Icon = nullptr;

    /** 总开关，可通过组件或运行时接口更改。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="显示标记"))
    bool bVisible = true;

    /** 超出当前地图视野时保留方向箭头。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="显示边缘箭头"))
    bool bShowEdgeArrow = true;

    /** 按当前本地玩家的任务状态筛选，适用于任务目的地或提交地点。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图|任务", meta=(DisplayName="按任务状态显示"))
    bool bFilterByQuestState = false;

    /** 需要监听的任务系列。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图|任务", meta=(DisplayName="任务系列ID", Categories="任务", EditCondition="bFilterByQuestState", EditConditionHides))
    FGameplayTag QuestSeriesId;

    /** 需要监听的任务。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图|任务", meta=(DisplayName="任务ID", Categories="任务", EditCondition="bFilterByQuestState", EditConditionHides))
    FGameplayTag QuestId;

    /** 只有任务处于该状态时显示，例如进行中或可提交。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图|任务", meta=(DisplayName="要求任务状态", EditCondition="bFilterByQuestState", EditConditionHides))
    ELxQuestRuntimeState RequiredQuestState = ELxQuestRuntimeState::InProgress;

    /** 未接取的目标仅在前置条件已满足时显示，供路线与支线指引使用。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图|任务", meta=(DisplayName="仅在可接取时显示", EditCondition="bFilterByQuestState", EditConditionHides))
    bool bRequireAvailableQuest = false;
};

/** 已投影到圆形地图上的标记，不依赖具体界面像素尺寸。 */
USTRUCT(BlueprintType, meta=(DisplayName="小地图标记显示数据"))
struct LXARPG_API FLxMinimapMarkerView
{
    GENERATED_BODY()

    /** 来源标记，方便蓝图绘制自定义图标及文字。 */
    UPROPERTY(BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="来源标记"))
    FLxMinimapMarker Marker;

    /** 相对于圆心的归一化偏移，向右及向下为正，长度不大于边缘安全范围。 */
    UPROPERTY(BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="圆内归一化位置"))
    FVector2D NormalizedOffset = FVector2D::ZeroVector;

    /** 与玩家的水平距离，单位米且保留两位小数。 */
    UPROPERTY(BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="距离（米）", Units="m"))
    float DistanceMeters = 0.00f;

    /** 是否已超出视野，应使用方向箭头代替原图标。 */
    UPROPERTY(BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="是否为边缘箭头"))
    bool bAtEdge = false;

    /** 从地图正上方顺时针计算的方向角。 */
    UPROPERTY(BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="箭头朝向", Units="deg"))
    float ArrowAngleDegrees = 0.0f;
};
