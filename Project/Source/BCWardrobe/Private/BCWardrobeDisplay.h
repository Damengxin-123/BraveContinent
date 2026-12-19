#pragma once

#include "CoreMinimal.h"

class UBCWardrobeSet;
class USkeletalMeshComponent;
class ALxMenuPreviewActor;
struct FLxCharacterSaveRecord;
struct FGameplayTag;

/** 真实角色与菜单预览共享的分区显隐规则。 */
namespace BCWardrobeDisplay
{
    /** 每件衣服只控制当前骨架组件的材质槽，同一衣装可参与多个分区。 */
    void Apply(USkeletalMeshComponent* Body, const UBCWardrobeSet* Wardrobe, const TArray<FGameplayTag>& Items,
        TArray<TObjectPtr<USkeletalMeshComponent>>& Parts);

    /** 为只读选角模型还原初始或已存盘的着装，复用已有预览组件。 */
    void UpdateMenu(ALxMenuPreviewActor* Preview, const FLxCharacterSaveRecord* Record);
}
