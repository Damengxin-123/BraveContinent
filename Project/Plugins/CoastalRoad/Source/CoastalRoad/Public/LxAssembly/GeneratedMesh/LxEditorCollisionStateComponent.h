#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxEditorCollisionStateComponent.generated.h"

/** 随编辑器对象复制的碰撞恢复记录，防止复制或撤销丢失用户原来的开关。 */
UCLASS(NotBlueprintable, HideCategories=(ComponentTick, Activation, Tags, AssetUserData, "生成优化"),
    meta=(DisplayName="编辑碰撞恢复记录", Category="生成优化"))
class COASTALROAD_API ULxEditorCollisionStateComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    /** 仅编辑器保留该记录，不参与游戏逻辑或打包输出。 */
    ULxEditorCollisionStateComponent()
    {
        PrimaryComponentTick.bCanEverTick = false;
        bAutoActivate = false;
        bEditableWhenInherited = false;
#if WITH_EDITORONLY_DATA
        bIsEditorOnly = true;
#endif
    }
    /** 本轮预览之前用户配置的Actor碰撞总开关。 */
    UPROPERTY(VisibleAnywhere, meta=(DisplayName="原始碰撞开关", Category="生成优化"))
    bool bOriginalCollision = true;
    /** 是否仍有尚未恢复的临时碰撞覆盖值，复制对象时一并保留。 */
    UPROPERTY(VisibleAnywhere, meta=(DisplayName="等待恢复碰撞", Category="生成优化"))
    bool bSuspended = false;
};
