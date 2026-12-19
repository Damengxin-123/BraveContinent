#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/Actor.h"
#include "BCMeadow.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/** 勇者大陆的近景草甸，仅在放置本对象的世界中随本机视点生成。 */
UCLASS(HideCategories=(Actor, Collision, Input, Replication, Networking, HLOD, LOD, Navigation, Physics, Cooking, Tick), meta=(DisplayName="近景草甸"))
class BRAVECONTINENT_API ABCMeadow : public AActor
{
	GENERATED_BODY()

public:
	/** 创建常驻、无碰撞的草甸容器。 */
	ABCMeadow();

#if WITH_EDITOR
	/** 注册透视视口预览，兼容编辑器暂停场景时钟的情况。 */
	virtual void PostRegisterAllComponents() override;
#endif
	/** 卸载草甸时释放草地排除盒与编辑器预览回调。 */
	virtual void PostUnregisterAllComponents() override;

	/** 分批补齐视点附近的地块。 */
	virtual void Tick(float DeltaSeconds) override;

	/** 重新配置时保留可复用的临时部件。 */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** 草甸的主体草簇。 */
	UPROPERTY(EditAnywhere, Category="草甸|植物", meta=(DisplayName="草簇"))
	TObjectPtr<UStaticMesh> GrassMesh;

	/** 第一种野花。 */
	UPROPERTY(EditAnywhere, Category="草甸|植物", meta=(DisplayName="野花一"))
	TObjectPtr<UStaticMesh> FlowerMesh;

	/** 第二种野花。 */
	UPROPERTY(EditAnywhere, Category="草甸|植物", meta=(DisplayName="野花二"))
	TObjectPtr<UStaticMesh> SecondFlowerMesh;

	/** 林缘的阔叶地被。 */
	UPROPERTY(EditAnywhere, Category="草甸|植物", meta=(DisplayName="阔叶地被"))
	TObjectPtr<UStaticMesh> LeafMesh;

	/** 可选的草簇材质。 */
	UPROPERTY(EditAnywhere, Category="草甸|材质", meta=(DisplayName="草簇材质"))
	TObjectPtr<UMaterialInterface> GrassMaterial;

	/** 可选的第一种野花材质。 */
	UPROPERTY(EditAnywhere, Category="草甸|材质", meta=(DisplayName="野花一材质"))
	TObjectPtr<UMaterialInterface> FlowerMaterial;

	/** 可选的第二种野花材质。 */
	UPROPERTY(EditAnywhere, Category="草甸|材质", meta=(DisplayName="野花二材质"))
	TObjectPtr<UMaterialInterface> SecondFlowerMaterial;

	/** 可选的阔叶地被材质。 */
	UPROPERTY(EditAnywhere, Category="草甸|材质", meta=(DisplayName="地被材质"))
	TObjectPtr<UMaterialInterface> LeafMaterial;

	/** 地图烘焙脚本写入的压缩生境位图，留空时仅按地形筛选。 */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="草甸|生境", meta=(DisplayName="生境数据"))
	FString HabitatCode;

private:
#if WITH_EDITOR
	/** 编辑器预览回调，独立于游戏时钟。 */
	FTSTicker::FDelegateHandle PreviewHandle;
#endif
	/** 在当前视点补齐近景，编辑和游戏使用相同的分区与种子。 */
	void UpdateMeadow();
	/** 一个循环复用的地块，仅存放草簇和一种局部伴生植物。 */
	struct FPatch
	{
		/** 对应世界网格的坐标。 */
		FIntPoint Cell = FIntPoint(MAX_int32, MAX_int32);
		/** 尚未加载地面的重试时刻，单位秒。 */
		double RetryAt = 0.00;
		/** 临时实例部件由所属对象持有，不写入关卡。 */
		TWeakObjectPtr<UInstancedStaticMeshComponent> Layers[2];
	};

	/** 地块按九行九列循环使用，切换场景后自动释放。 */
	FPatch Patches[81];
	/** 解压后的生境位图，只在本地视点需要时读取。 */
	TArray<uint8> Habitat;
	/** 避免无效编码触发重复解压。 */
	bool bReadHabitat = false;

	/** 判断世界米制坐标能否种植，排除白石城和禁种区域。 */
	bool CanPlant(double X, double Y);
	/** 对一个地块采样地形并批量更新可见实例。 */
	void FillPatch(FPatch& Patch, const FIntPoint& Cell, double Now);
};
