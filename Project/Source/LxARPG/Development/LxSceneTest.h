#pragma once

#if !UE_BUILD_SHIPPING
class UWorld;
class UClass;
class APawn;
class ALxPlayerController;
class ULxMainMenuSubsystem;
struct FLxCharacterSaveRecord;

/** 开发环境中单机场景试运行的辅助逻辑。 */
namespace LxSceneTest
{
	/** 读取当前地图的临时角色开关。 */
	bool IsEnabled(UWorld* World);
	/** 等待出生区流送完成，构建仅本次有效的角色记录。 */
	bool PrepareCharacter(ALxPlayerController* Controller, ULxMainMenuSubsystem* Menu, UClass* SpawnClass, FLxCharacterSaveRecord& Record);
	/** 接管临时角色的视角和输入。 */
	void StartControl(ALxPlayerController* Controller, APawn* Pawn);
}
#endif
