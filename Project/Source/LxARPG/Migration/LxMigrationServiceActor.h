#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxMigrationServiceActor.generated.h"
class UStaticMeshComponent;
class UTextRenderComponent;
class ULxInteractableComponent;

/** 用已有引擎几何体承载对话、交易、仓库、宝箱、任务和打造测试。 */
UCLASS(Blueprintable, meta=(DisplayName="架构测试服务台"))
class LXARPG_API ALxMigrationServiceActor : public AActor
{
    GENERATED_BODY()
public:
    /** 创建展示组件和统一交互提供组件。 */
    ALxMigrationServiceActor();
    /** 服务台的可替换现成网格，不包含网格生成逻辑。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="测试服务台", meta=(DisplayName="展示网格"))
    TObjectPtr<UStaticMeshComponent> DisplayMesh;
    /** 显示测试用途。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="测试服务台", meta=(DisplayName="服务说明"))
    TObjectPtr<UTextRenderComponent> Label;
    /** 原架构交互组件，运行及存档使用同一套真实数据。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="测试服务台", meta=(DisplayName="交互组件"))
    TObjectPtr<ULxInteractableComponent> Interaction;
};
