#pragma once

#include "CoreMinimal.h"
#include "LxEnergyBeamSpec.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** 固定光束一端的参照物。 */
UENUM(BlueprintType, meta=(DisplayName="能量光束锚点"))
enum class ELxEnergyBeamAnchor : uint8
{
    Caster UMETA(DisplayName="施法释放点"),
    Target UMETA(DisplayName="命中目标或瞄准点")
};

/** 法线沿光束发射方向的单层装饰，模型本地正 Z 为正面。 */
USTRUCT(BlueprintType, meta=(DisplayName="光束装饰层"))
struct FLxEnergyBeamLayer
{
    GENERATED_BODY()
    /** 装饰中心沿完整光束的相对位置，零为起点，一为终点。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="装饰", meta=(DisplayName="轴向位置", ClampMin="0", ClampMax="1"))
    float Position = 0.50f;
    /** 装饰的外接半径，以米计。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="装饰", meta=(DisplayName="阵面半径（米）", ClampMin="0.01", Units="m", Delta="0.01"))
    float RadiusMeters = 1.50f;
    /** 沿光束轴的初始旋转角。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="装饰", meta=(DisplayName="初始转角（度）"))
    float AngleDegrees = 0.00f;
    /** 绕自身法线旋转，负值表示反向。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="装饰", meta=(DisplayName="转速（度/秒）"))
    float DegreesPerSecond = 24.00f;
    /** 可替换默认阵面或使用立体装饰模型。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="装饰", meta=(DisplayName="装饰模型"))
    TObjectPtr<UStaticMesh> Mesh;
    /** 可替换默认阵纹材质。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="装饰", meta=(DisplayName="装饰材质"))
    TObjectPtr<UMaterialInterface> Material;
    /** 默认材质使用的线性辉光颜色。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="装饰", meta=(DisplayName="阵纹辉光"))
    FLinearColor Color = FLinearColor(0.30f,1.00f,2.00f);
};

/** 一段独立的发射、持续和命中配置；多个段通过流程的结束引脚串联。 */
USTRUCT(BlueprintType, meta=(DisplayName="能量光束配置"))
struct LXARPG_API FLxEnergyBeamSpec
{
    GENERATED_BODY()
    /** 释放点随施法者更新，目标锚点优先跟随选中的角色。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="锚点来源"))
    ELxEnergyBeamAnchor Anchor = ELxEnergyBeamAnchor::Caster;
    /** 有主手法杖时优先跟随指定插槽；无杖时跟随角色释放点。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="杖尖插槽", EditCondition="Anchor == ELxEnergyBeamAnchor::Caster", EditConditionHides))
    FName StaffTipSocket = TEXT("杖尖");
    /** 勾选时锚点位于终点，适合从高空指向目标。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="锚点位于终点"))
    bool bAnchorAtEnd = false;
    /** 从释放点连接锁定目标，逐帧跟随目标并持续到主动停止。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="持续锁定目标"))
    bool bTrackTarget = false;
    /** 世界坐标中的发射方向，运行时归一化。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="世界发射方向"))
    FVector Direction = FVector::UpVector;
    /** 固定长度，云层位于反方向时也使用此长度。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="光束长度（米）", ClampMin="0.01", Units="m", Delta="0.01"))
    float LengthMeters = 30.00f;
    /** 将自由端延伸到指定世界高度，方便多束共享同一片云层。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="自由端对齐云层高度"))
    bool bUseCloudHeight = false;
    /** 自由端所在云层的世界 Z 高度。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|定位", meta=(DisplayName="云层高度（米）", EditCondition="bUseCloudHeight", Units="m", Delta="0.01"))
    float CloudHeightMeters = 60.00f;
    /** 束体与伤害判定的共同半径。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|表现", meta=(DisplayName="光束半径（米）", ClampMin="0.01", Units="m", Delta="0.01"))
    float RadiusMeters = 0.20f;
    /** 束体从起点伸展至终点所用时间，零为立即贯通。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|表现", meta=(DisplayName="发射时间（秒）", ClampMin="0", Units="s", Delta="0.01"))
    float TravelSeconds = 0.30f;
    /** 贯通后完整保留光束的时间。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|表现", meta=(DisplayName="持续时间（秒）", ClampMin="0.01", Units="s", Delta="0.01"))
    float HoldSeconds = 1.00f;
    /** 束体、核心与默认装饰各自使用材质发光。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|表现", meta=(DisplayName="束体辉光"))
    FLinearColor Color = FLinearColor(0.15f,0.70f,2.00f);
    /** 装饰按各自轴向位置依次显现。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|表现", meta=(DisplayName="轴向装饰层", TitleProperty="Position"))
    TArray<FLxEnergyBeamLayer> Layers;
    /** 关闭后仍播放束体与装饰并触发结束出口。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|命中", meta=(DisplayName="启用光束命中"))
    bool bHitEnabled = false;
    /** 贯通时立即检测，之后按此间隔检测；零表示只检测一次。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="光束|命中", meta=(DisplayName="命中间隔（秒）", ClampMin="0", Units="s", Delta="0.01", EditCondition="bHitEnabled"))
    float HitIntervalSeconds = 0.50f;
    /** 校验几何方向、尺寸和计时参数。 */
    bool IsValid() const;
};
