#pragma once
#include "PCGSettings.h"
#include "MeadowGroundingSettings.generated.h"

/** 保留景观种子、水平位置和缩放，将落点校正到支撑面并沿世界 Z 轴直立。 */
UCLASS(BlueprintType,meta=(DisplayName="景观贴地直立"))
class MEADOWGROUNDING_API UMeadowGroundingSettings : public UPCGSettings
{
    GENERATED_BODY()
protected:
    /** 接收景观采样点。 */
    virtual TArray<FPCGPinProperties> InputPinProperties() const override {return DefaultPointInputPinProperties();}
    /** 输出支撑面和朝向已经校正的点。 */
    virtual TArray<FPCGPinProperties> OutputPinProperties() const override {return DefaultPointOutputPinProperties();}
    /** 创建贴地执行体。 */
    virtual FPCGElementPtr CreateElement() const override;
#if WITH_EDITOR
    /** 在 PCG 图中显示中文标题。 */
    virtual FText GetDefaultNodeTitle() const override {return NSLOCTEXT("MeadowGrounding","Ground","景观贴地直立");}
#endif
};
