#pragma once
#include "LxEquipmentCraftingWidget.h"
#include "LxForgeWidget.generated.h"

class USoundBase;
/** 升阶提示独立占用模态窗口，动画结束后只接受确认按钮。 */
UCLASS(Blueprintable, DisplayName="装备升阶提示")
class LXARPG_API ULxForgePromotion : public ULxUIBaseObject
{
    GENERATED_BODY()
public:
    /** 设置真实结算结果并开始入场。 */
    void Start(const FLxEquipmentCraftResult& Result);
    /** 由确认按钮控制退出，忽略普通关窗快捷键。 */
    virtual void CloseUIDisplay() override {}
protected:
    /** 根据经过时间播放光环扩散与标题淡入。 */
    virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
private:
    /** 已播放的入场秒数。 */
    float Elapsed = 0.f;
    /** 完成播放后释放模态窗口。 */
    UFUNCTION()
    void Confirm();
};

/** 左侧打造面板，复用装备选择、实时报价与服务端结算。 */
UCLASS(Blueprintable, DisplayName="工坊打造界面")
class LXARPG_API ULxForgeWidget : public ULxEquipmentCraftingWidget
{
    GENERATED_BODY()
protected:
    /** 收到实际结算结果后播放对应反馈。 */
    virtual void PresentCraftResult(const FLxEquipmentCraftResult& Result) override;
    /** 根据当前武器配置展示基础攻击数值。 */
    virtual void RefreshUIFromSnapshot_Implementation() override;
    /** 按一秒时长驱动图标框的光效。 */
    virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
    /** 离开服务时释放升阶提示。 */
    virtual void NativeDestruct() override;
    /** 金属敲击音。 */
    UPROPERTY(EditDefaultsOnly,Category="打造反馈",DisplayName="敲击音效")
    TObjectPtr<USoundBase> HammerSound;
    /** 正向调整的回响。 */
    UPROPERTY(EditDefaultsOnly,Category="打造反馈",DisplayName="词条增长音效")
    TObjectPtr<USoundBase> GrowthSound;
    /** 成功新增词条的音效。 */
    UPROPERTY(EditDefaultsOnly,Category="打造反馈",DisplayName="新增词条音效")
    TObjectPtr<USoundBase> AdditionSound;
    /** 独立升阶提示蓝图。 */
    UPROPERTY(EditDefaultsOnly,Category="打造反馈",DisplayName="升阶提示类型")
    TSubclassOf<ULxForgePromotion> PromotionClass;
private:
    /** 当前升阶提示不延长其生命周期。 */
    TWeakObjectPtr<ULxForgePromotion> Promotion;
    /** 图标光效的剩余秒数。 */
    float GlowRemaining = 0.f;
};
