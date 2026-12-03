#pragma once

#include "CoreMinimal.h"
#include "Components/ArrowComponent.h"
#include "LxDriveAIPause.h"
#include "LxDriverSeatComponent.generated.h"

class ACharacter;
class USphereComponent;
class ULxCompanionComponent;

/** 专用载具在服务端接收方向轴；退出时额外收到一次零输入。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLxVehicleInput, FVector2D, Input, float, ViewYaw);

/** 可驾驶对象的唯一驾驶位。红箭头原点对齐玩家胶囊中心，箭头指向玩家正前方。 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), DisplayName="驾驶座位",
	HideCategories=(ArrowComponent, Rendering, Collision, Physics, Lighting, Navigation, HLOD, LOD, Tags, Activation, ComponentTick, AssetUserData))
class LXARPG_API ULxDriverSeatComponent : public UArrowComponent
{
	GENERATED_BODY()

public:
	/** 创建仅供编辑时定位的红色箭头。 */
	ULxDriverSeatComponent();
	/** 开始游戏时登记随座位移动的交互范围。 */
	virtual void BeginPlay() override;
	/** 目标卸载或销毁时释放驾驶者与范围。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 同步占用状态，供附近玩家筛选入口。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 动物按镜头方向行走，载具用前后轴进退、左右轴转向。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="驾驶", DisplayName="动物骑乘")
	bool bAnimal = true;

	/** 从座位中心向外检测玩家胶囊的半径。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="驾驶", DisplayName="交互半径（米）", meta=(Units="m", ClampMin="0.01", Delta="0.01"))
	float InteractionRadiusMeters = 2.50f;

	/** 从座位向两侧和四周检查可站立位置的水平距离。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="驾驶", DisplayName="下车距离（米）", meta=(Units="m", ClampMin="0.01", Delta="0.01"))
	float ExitDistanceMeters = 1.50f;

	/** 开启后将轴值交给蓝图或专用底盘处理。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="驾驶|移动", DisplayName="自定义驾驶移动")
	bool bCustomMovement = false;

	/** 普通可移动物体的平移速度，角色继续使用自身运动速度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="驾驶|移动", DisplayName="普通物体速度（米每秒）", meta=(EditCondition="!bCustomMovement", ClampMin="0.01", Delta="0.01"))
	float SpeedMetersPerSecond = 6.00f;

	/** 载具最大转向角速度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="驾驶|移动", DisplayName="载具转速（度每秒）", meta=(EditCondition="!bAnimal && !bCustomMovement", ClampMin="0.00"))
	float TurnRate = 90.00f;

	/** 自定义移动的服务端事件，X 为左右，Y 为前后，ViewYaw 为镜头水平角。 */
	UPROPERTY(BlueprintAssignable, Category="驾驶|移动", DisplayName="接收驾驶输入")
	FLxVehicleInput OnVehicleInput;

	/** 即时校验距离、占用及双方的可用状态。 */
	UFUNCTION(BlueprintPure, Category="驾驶", DisplayName="可以驾驶")
	bool CanDrive(ACharacter* Rider) const;

	/** 返回当前驾驶者，无人驾驶时为空。 */
	UFUNCTION(BlueprintPure, Category="驾驶", DisplayName="获取驾驶者")
	ACharacter* GetDriver() const { return Driver; }

private:
	friend class ULxCompanionComponent;
	/** 持续检查目标存活和控制权。 */
	bool IsUsable() const;
	/** 占用座位并暂停自主行动。 */
	void Acquire(ACharacter* Rider);
	/** 撤销驾驶期间临时设置的运动参数，恢复 AI。 */
	void Release();
	/** 在权威端执行本帧输入。 */
	void Drive(FVector2D Input, float ViewYaw, float DeltaSeconds);
	/** 寻找可落脚且胶囊不会穿过障碍物的出口。 */
	bool FindExit(ACharacter* Rider, FVector& OutLocation) const;

	/** 权威端指定的唯一驾驶者。 */
	UPROPERTY(Transient, Replicated)
	TObjectPtr<ACharacter> Driver;
	/** 复用玩家交互探测的被动球体。 */
	UPROPERTY(Transient)
	TObjectPtr<USphereComponent> Range;
	/** 仅保存本次驾驶实际暂停的行为。 */
	FLxDriveAIPause PausedAI;
	/** 无控制器的动物是否原本也执行运动。 */
	bool bWasRunningWithoutController = false;
	/** 驾驶前是否朝移动方向旋转。 */
	bool bWasOrienting = false;
	/** 驾驶前是否朝控制器旋转。 */
	bool bWasUsingDesiredRotation = false;
	/** 无控制器目标驾驶前是否处于停用运动状态。 */
	bool bWasStationary = false;
};
