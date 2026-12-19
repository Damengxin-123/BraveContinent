#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxRestSeat.generated.h"

class ALxPlayerCharacter;
class UAnimSequence;
class ULxInteractableComponent;
class ULxRestWidget;
class UStaticMeshComponent;

/** 一套骨架的坐下动画及其座面和前向校准。 */
USTRUCT(BlueprintType, meta=(DisplayName="休息动画配置"))
struct FLxRestAnimation
{
	GENERATED_BODY()

	/** 播放一次后停留在末帧的坐下动画。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="休息|动画", meta=(DisplayName="坐下动画"))
	TObjectPtr<UAnimSequence> Sequence;
	/** 动画末帧的坐垫接触面，相对网格原点的高度，单位为米。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="休息|动画", meta=(DisplayName="动画坐面高度（米）"))
	float SeatHeightMeters = 0.44f;
	/** 动画内的朝前方向，相对网格局部 X 轴的角度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="休息|动画", meta=(DisplayName="动画前向角度"))
	float ForwardYaw = 90.00f;
};

/** 可复用的单人休息座位，使用任意静态网格作为外观。 */
UCLASS(Blueprintable, HideCategories=(Input, HLOD, Cooking, DataLayers, WorldPartition, LevelInstance),
	meta=(DisplayName="休息座位", Category="交互"))
class LXARPG_API ALxRestSeat : public AActor
{
	GENERATED_BODY()

public:
	/** 创建网格和标准交互入口。 */
	ALxRestSeat();
	/** 初始化以米配置的交互范围。 */
	virtual void PostInitializeComponents() override;
	/** 座位卸载时立即结束正在进行的休息。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 复制当前占用者，供各玩家刷新入口。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 检查占用、角色状态及可用的坐下动画。 */
	bool CanSeat(const ALxPlayerCharacter* Player) const;

	/** 用于长椅、木椅等场景道具的可替换网格。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="休息|外观", meta=(DisplayName="座位网格"))
	TObjectPtr<UStaticMeshComponent> SeatMesh;
	/** 坐垫表面的局部位置，单位为米。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="休息|座位", meta=(DisplayName="座面位置（米）"))
	FVector SeatPositionMeters = FVector(0.00, 0.00, 0.44);
	/** 角色相对座位局部 X 轴的水平朝向，单位为度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="休息|座位", meta=(DisplayName="坐下朝向"))
	float SeatYaw = 90.00f;
	/** 玩家可发起休息交互的范围，单位为米。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="休息|座位", meta=(DisplayName="交互半径（米）", ClampMin="0.10"))
	float InteractionRadiusMeters = 2.00f;
	/** 按角色网格骨架选择坐下动画，相同骨架优先于兼容骨架。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="休息|动画", meta=(DisplayName="坐下动画列表"))
	TArray<FLxRestAnimation> SitAnimations;
	/** 布局蓝图配置底部的时间加速入口。 */
	UPROPERTY(EditDefaultsOnly, Category="休息|界面", meta=(DisplayName="休息界面"))
	TSubclassOf<ULxRestWidget> RestWidgetClass;

private:
	friend class ULxPlayerInteractionProbeComponent;
	friend class ULxCharacterMovementManagementComponent;
	friend class ULxManagedDisplacementModule;
	/** 返回该角色可以播放的动画。 */
	const FLxRestAnimation* FindAnimation(const ALxPlayerCharacter* Player) const;
	/** 登记或释放占用者并刷新交互列表。 */
	void SetOccupant(ALxPlayerCharacter* Player);
	/** 本地收到占用变化时重新计算入口。 */
	UFUNCTION()
	void OnRep_Occupant();
	/** 标准交互组件提供范围检测和交互树。 */
	UPROPERTY()
	TObjectPtr<ULxInteractableComponent> Interaction;
	/** 同时只允许一名玩家使用座位。 */
	UPROPERTY(ReplicatedUsing=OnRep_Occupant)
	TObjectPtr<ALxPlayerCharacter> Occupant;
};
