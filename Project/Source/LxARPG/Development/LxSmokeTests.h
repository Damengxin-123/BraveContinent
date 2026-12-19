#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace LxDedicatedSmoke
{
	/** 注册显式启动的专用服测试。 */
	void Initialize();
}

namespace LxLANSmoke
{
#if WITH_EDITOR
	/** 注册编辑器双进程测试。 */
	void Initialize();
#endif

	/** 测试进程不写入玩家的正式局域网首选项。 */
	inline bool UsesTemporaryPreferences()
	{
		FString Role;
		return FParse::Value(FCommandLine::Get(), TEXT("LxLANSmokeRole="), Role);
	}

	/** 以测试前缀隔离房间，访客不会误入玩家的真实房间。 */
	inline void OverrideRoomName(FString& Name)
	{
		FString Prefix;
		if (UsesTemporaryPreferences() && FParse::Value(FCommandLine::Get(), TEXT("LxMenuSavePrefix="), Prefix)
			&& Prefix.StartsWith(TEXT("LxLANSmoke_"))) Name = Prefix;
	}
}

namespace LxSmokeTests
{
	/** 模块加载时安装测试入口，只有显式带参数的测试进程才启动用例。 */
	inline void Initialize()
	{
#if WITH_EDITOR
		LxLANSmoke::Initialize();
#endif
		LxDedicatedSmoke::Initialize();
	}
}
#endif
