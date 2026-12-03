#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LxMigrationAssetLibrary.generated.h"
class ALxPlayerController;
class UAnimSequence;
class ALxPlayerCharacter;
class ULxInteractionTreeAsset;

/** 迁移配置构建与检查工具，引用修复只作用于明确提交的既有资产。 */
UCLASS(meta=(DisplayName="架构迁移测试资产工具"))
class LXARPGEDITOR_API ULxMigrationAssetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** 验证技能拖入快捷栏所用的槽位接收协议，不生成额外物品。 */
    UFUNCTION(BlueprintCallable, Category="架构迁移|测试", meta=(DisplayName="验证技能快捷栏引用"))
    static bool CheckSkillShortcutReference(ALxPlayerCharacter* Player, int32 SkillIndex, int32 ShortcutIndex);
    /** 清理已选模板动画的失效预览引用，不导入网格、不修改动画轨道。 */
    UFUNCTION(BlueprintCallable, Category="架构迁移|修复", meta=(DisplayName="修复动画遗留编辑引用"))
    static int32 RepairAnimationEditorReferences(const TArray<UAnimSequence*>& Animations);
    /** 从已筛选的 JSON 构建真实数据表及角色、技能和职业样例。 */
    UFUNCTION(BlueprintCallable, Category="架构迁移|测试", meta=(DisplayName="构建架构测试资产"))
    static FString BuildSampleAssets();
    /** 向已有交互树附加职业教学节点，已有节点 ID 和画布布局继续沿用。 */
    UFUNCTION(BlueprintCallable, Category="交互树|设置", meta=(DisplayName="追加职业教学节点", Categories="职业"))
    static bool AppendProfessionTeaching(ULxInteractionTreeAsset* Tree, FGameplayTag Profession);
    /** 验证工具复用 UI 拖放所调用的服务端换装入口，不直接修改容器或属性。 */
    UFUNCTION(BlueprintCallable, Category="架构迁移|测试", meta=(DisplayName="验证装备槽位转移"))
    static void CheckEquipmentSlotTransfer(ALxPlayerController* Controller, bool bFromEquipment, int32 SourceIndex, int32 TargetIndex);
};
