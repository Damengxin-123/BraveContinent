#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "LxRoleSaveParticipant.generated.h"

struct FLxCharacterSaveRecord;

/** 角色功能通过默认子对象登记自己的存档逻辑。 */
UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint, DisplayName="角色存档参与者"))
class ULxRoleSaveParticipant : public UInterface
{
	GENERATED_BODY()
};

/** 采集、预检和应用分开，任一预检失败时保留全部运行数据。 */
class LXARPG_API ILxRoleSaveParticipant
{
	GENERATED_BODY()
public:
	/** 只填充自己负责的存档字段。 */
	virtual bool CapturePart(FLxCharacterSaveRecord& Record) const = 0;
	/** 只读校验，禁止修改角色。 */
	virtual bool ValidatePart(const FLxCharacterSaveRecord& Record) { return true; }
	/** 全部模块校验通过后应用已确认的记录。 */
	virtual bool ApplyPart(const FLxCharacterSaveRecord& Record) { return true; }
};

/** 记录角色身份和预览外观。种族、角色类和配置由生成流程在创建角色前读取。 */
UCLASS(EditInlineNew, DefaultToInstanced, DisplayName="角色档案存档模块")
class ULxRoleProfileSaveModule : public UObject, public ILxRoleSaveParticipant
{
	GENERATED_BODY()
public:
	/** 采集档案展示数据，避免死亡姿态污染存档。 */
	virtual bool CapturePart(FLxCharacterSaveRecord& Record) const override;
};
