#pragma once
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "LxRoadLampsComponent.generated.h"

class USpotLightComponent;
class ULxRoadLampsComponent;

/** 沿道路起点朝向终点观察时的布灯侧。 */
UENUM(BlueprintType, meta=(DisplayName="路灯布置侧"))
enum class ELxRoadLampSide : uint8
{
 None UMETA(DisplayName="不生成"),
 Left UMETA(DisplayName="左侧"),
 Right UMETA(DisplayName="右侧"),
 Both UMETA(DisplayName="两侧")
};

/** 对应 Blender 场景中的两套晶石路灯。 */
UENUM(BlueprintType, meta=(DisplayName="晶石路灯类型"))
enum class ELxRoadLampKind : uint8
{
 Road UMETA(DisplayName="车行单头（只照马路）"),
 Dual UMETA(DisplayName="车行与行人双头")
};

/** 道路实例的路灯布局设置。 */
USTRUCT(BlueprintType, meta=(DisplayName="路灯设置"))
struct COASTALROAD_API FLxRoadLampSettings
{
 GENERATED_BODY()
 /** 两侧相对于道路控制点的行进顺序。 */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="路灯",meta=(DisplayName="生成在哪一侧"))
 ELxRoadLampSide Side=ELxRoadLampSide::None;
 /** 同侧相邻灯柱沿实际道路中心线的间距。 */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="路灯",meta=(DisplayName="路灯间隔（米）",ClampMin="1.00",Units="m",MinFractionalDigits="2",MaxFractionalDigits="2"))
 float Spacing=30.00f;
 /** 单头照车道；双头的副灯朝向步道。 */
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="路灯",meta=(DisplayName="路灯类型"))
 ELxRoadLampKind Kind=ELxRoadLampKind::Road;
};

/** 项目可在游戏开始布灯时接入同一个世界时钟。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FLxRoadLampClockRequested,ULxRoadLampsComponent*);

/** 同一道路共享灯具网格与材质，按灯头复用实际聚光灯。 */
UCLASS(NotBlueprintable,meta=(DisplayName="沿路晶灯"))
class COASTALROAD_API ULxRoadLampsComponent : public UInstancedStaticMeshComponent
{
 GENERATED_BODY()
public:
 /** 配置路灯共享网格、移动性和灯柱碰撞。 */
 ULxRoadLampsComponent();
 /** 接收完成路口避让后的世界变换；几何和点位相同时复用已有实例。 */
 void ApplyLayout(const TArray<FTransform>& Poses,ELxRoadLampKind Kind);
 /** 同时控制晶核自发光和车道、步道配光。 */
 void SetBrightness(float Alpha);
 /** 向游戏模块提供昼夜调度接入点。 */
 static FLxRoadLampClockRequested& OnClockRequested();
protected:
 /** 关卡加载或撤销后恢复未序列化的配光组件。 */
 virtual void OnRegister() override;
 /** 解除注册时释放派生的临时光源。 */
 virtual void OnUnregister() override;
 /** 游戏开始后绑定昼夜调度。 */
 virtual void BeginPlay() override;
private:
 /** 车行单头模型的可烹饪引用。 */
 UPROPERTY()
 TSoftObjectPtr<UStaticMesh> SingleMesh;
 /** 两侧配光双头模型的可烹饪引用。 */
 UPROPERTY()
 TSoftObjectPtr<UStaticMesh> DualMesh;
 /** 按实例及灯头次序复用，只依据已保存布局重建。 */
 UPROPERTY(Transient,DuplicateTransient)
 TArray<TObjectPtr<USpotLightComponent>> Lights;
 /** 当前照明亮度比例。 */
 float Brightness=1.f;
 /** 本世界运行期间只申请一次照明时钟。 */
 bool bClockRequested=false;
 /** 同步独立光源数量、位置与方向。 */
 void SyncLights();
 /** 首次在运行中的道路上启用路灯时请求世界时钟。 */
 void RequestClock();
};
