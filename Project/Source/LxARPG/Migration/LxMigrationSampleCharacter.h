#pragma once
#include "CoreMinimal.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxMigrationSampleCharacter.generated.h"

/** 仅为架构试验场提供初始内容，业务操作仍全部经过原角色模块。 */
UCLASS(Blueprintable, meta=(DisplayName="架构测试旅人"))
class LXARPG_API ALxMigrationSampleCharacter : public ALxPlayerCharacter
{
    GENERATED_BODY()
public:
    /** 资产未迁移时，为模板角色提供带释放身份的测试动作时序。 */
    virtual void Tick(float DeltaSeconds) override;
    /** 接入正式动作动画后关闭此项，改由动画通知驱动原技能流程。 */
    UPROPERTY(EditDefaultsOnly, Category="架构测试", meta=(DisplayName="启用占位施法时序"))
    bool bEnablePlaceholderCasting = true;
    /** 新档初始背包物品，读档时由保存内容覆盖。 */
    UPROPERTY(EditDefaultsOnly, Category="架构测试", meta=(DisplayName="初始物品"))
    TArray<FLxItemQuote> InitialItems;
    /** 新档初始技能标签。 */
    UPROPERTY(EditDefaultsOnly, Category="架构测试", meta=(DisplayName="初始技能"))
    TArray<FGameplayTag> InitialSkills;
    /** 新档初始学习职业。 */
    UPROPERTY(EditDefaultsOnly, Category="架构测试", meta=(DisplayName="初始职业"))
    TArray<FGameplayTag> InitialProfessions;
protected:
    /** 初始化样例内容后交由存档系统恢复已存在的个人进度。 */
    virtual void InitializeDefaultGameplayContent() override;
private:
    /** 角色初始化可被控制器多次请求，初始物品只发放一次。 */
    bool bDefaultContentApplied = false;
    /** 当前占位动作对应的施法身份，取消后立即失效。 */
    FGuid PlaceholderCastID;
    /** 当前占位动作经过时间，单位秒。 */
    float PlaceholderElapsedSeconds = 0.00f;
    /** 当前身份是否已发送执行通知，防止重复命中。 */
    bool bPlaceholderReleased = false;
};
