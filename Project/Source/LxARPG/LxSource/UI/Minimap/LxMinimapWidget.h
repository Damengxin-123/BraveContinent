#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxMinimapTypes.h"
#include "LxMinimapWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class ULxMinimapMapData;

/** 圆形小地图HUD；C++管理投影及绘制，子类蓝图保存尺寸、位置与按钮布局。 */
UCLASS(Blueprintable, BlueprintType, meta=(DisplayName="小地图界面", Category="HUD|小地图"), HideCategories=("UI界面|拖动"))
class LXARPG_API ULxMinimapWidget : public ULxUIBaseObject
{
    GENERATED_BODY()

public:
    /** 当前关卡默认地图，世界子系统可以按区域覆盖。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="默认地图配置"))
    TObjectPtr<ULxMinimapMapData> DefaultMapData = nullptr;

    /** 圆形采样材质，使用地图纹理、中心UV和采样范围三个参数。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="圆形底图材质"))
    TObjectPtr<UMaterialInterface> MapMaterial = nullptr;

    /** 地图显示半径，单位米且精确到两位小数。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="显示半径（米）", Units="m", ClampMin="1.00", Delta="0.01"))
    float ViewRadiusMeters = 100.00f;

    /** 放大后允许的最小显示半径。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="最小半径（米）", Units="m", ClampMin="1.00", Delta="0.01"))
    float MinRadiusMeters = 25.00f;

    /** 缩小后允许的最大显示半径。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="最大半径（米）", Units="m", ClampMin="1.00", Delta="0.01"))
    float MaxRadiusMeters = 400.00f;

    /** 每次缩放的倍率，无世界长度单位。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="缩放倍率", ClampMin="1.01", Delta="0.01"))
    float ZoomFactor = 1.50f;

    /** 默认外框颜色，可由子类蓝图调整。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图|样式", meta=(DisplayName="边框颜色"))
    FLinearColor BorderColor = FLinearColor(0.64f, 0.43f, 0.18f, 1.0f);

    /** 当前可见标记快照，蓝图也可用其制作自定义说明。 */
    UPROPERTY(Transient, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="可见标记"))
    TArray<FLxMinimapMarkerView> VisibleMarkers;

    /** 切换本控件的默认底图配置。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="设置默认地图配置"))
    void SetDefaultMapData(ULxMinimapMapData* MapData);

    /** 设置并限制地图半径，参数为米，拒绝非有限数值。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="设置地图显示半径"))
    void SetViewRadiusMeters(float RadiusMeters);

    /** 缩小可见范围，放大底图。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="放大小地图"))
    void ZoomIn();

    /** 扩大可见范围，缩小底图。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="缩小小地图"))
    void ZoomOut();

    /** 立即根据受控角色刷新底图与标记。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="刷新小地图"))
    void RefreshMinimap();

    /** 按米制位置与世界朝向刷新，亦供观战相机及编辑器预览复用。 */
    UFUNCTION(BlueprintCallable, Category="HUD|小地图", meta=(DisplayName="按观察位置刷新小地图"))
    void RefreshForLocation(FVector LocationMeters, float WorldYawDegrees);

    /** 投影并限制在圆形安全范围内；北方默认世界正X轴，角度顺时针。 */
    UFUNCTION(BlueprintPure, Category="HUD|小地图", meta=(DisplayName="计算圆形地图标记"))
    static FLxMinimapMarkerView ProjectMarker(const FLxMinimapMarker& Marker, FVector PlayerLocationMeters, float RadiusMeters, float NorthYawDegrees);

    /** 按当前本地玩家的任务状态判断标记是否应该显示。 */
    bool ShouldShowMarker(const FLxMinimapMarker& Marker) const;

    /** HUD角色上下文变化时刷新，任务筛选始终使用当前受控角色。 */
    virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* Component) override;

protected:
    /** 在蓝图设计器中也预览圆形底图和地图中心。 */
    virtual void NativePreConstruct() override;

    /** 绑定蓝图中的底图、区域名称、范围文字、放大与缩小控件。 */
    virtual void NativeConstruct() override;

    /** 解除按钮绑定及动态材质引用。 */
    virtual void NativeDestruct() override;

    /** 仅更新当前控件及已注册标记，不搜索场景对象。 */
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    /** 在蓝图底图位置绘制圆框、动态标记与玩家箭头。 */
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

    /** 鼠标位于圆内时允许滚轮缩放，圆外交还既有HUD输入逻辑。 */
    virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

    /** 标记更新后通知子类蓝图；可用于自定义地点说明。 */
    UFUNCTION(BlueprintImplementableEvent, Category="HUD|小地图", meta=(DisplayName="小地图标记已刷新"))
    void OnMinimapUpdated();

    /** 缩放变化时通知子类蓝图播放动画或更新额外信息。 */
    UFUNCTION(BlueprintImplementableEvent, Category="HUD|小地图", meta=(DisplayName="小地图缩放已改变"))
    void OnMinimapZoomChanged(float RadiusMeters);

private:
    /** 查找中文布局控件并绑定按钮，设计器与运行时共用。 */
    void InitializeMinimapControls();

    /** 返回世界覆盖配置或本蓝图默认配置。 */
    ULxMinimapMapData* GetEffectiveMapData() const;

    /** 根据配置的范围更新采样材质及文字。 */
    void UpdateMapAppearance(FVector PlayerLocationMeters);

    /** 圆形底图控件，对应蓝图中名为“底图”的图像。 */
    UPROPERTY(Transient)
    TObjectPtr<UImage> MapImage = nullptr;

    /** 当前区域标题。 */
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> MapNameText = nullptr;

    /** 以米显示当前半径的文字。 */
    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> RangeText = nullptr;

    /** 放大按钮。 */
    UPROPERTY(Transient)
    TObjectPtr<UButton> ZoomInButton = nullptr;

    /** 缩小按钮。 */
    UPROPERTY(Transient)
    TObjectPtr<UButton> ZoomOutButton = nullptr;

    /** 仅影响本控件的动态材质，不修改共享资源。 */
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> MapMID = nullptr;

    /** 缓存底图贴图，以避免逐帧重复更新纹理参数。 */
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> DisplayedTexture = nullptr;

    /** 玩家箭头相对于地图北方的顺时针角度。 */
    float PlayerHeadingDegrees = 0.0f;

    /** 尚无受控角色时不绘制虚假的玩家位置。 */
    bool bHasPlayerLocation = false;
};
