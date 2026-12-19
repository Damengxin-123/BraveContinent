#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace LxDedicatedSmokeSetup
{
	/** 仅在指定的独立测试数据库内准备联机用例，不修改其他数据库。 */
	template<typename StoreType>
	bool Prepare(StoreType& Store, const FString& Path)
	{
		FString SmokeDir;
		if (FParse::Param(FCommandLine::Get(), TEXT("LxSeedAccountSmoke"))
			&& FParse::Value(FCommandLine::Get(), TEXT("LxDedicatedSmokeDir="), SmokeDir)
			&& FPaths::GetCleanFilename(SmokeDir).StartsWith(TEXT("DedicatedSmoke_"))
			&& FPaths::IsSamePath(Path, SmokeDir / TEXT("accounts.db")))
		{
			const FString Password = FPlatformMisc::GetEnvironmentVariable(TEXT("LX_DEDICATED_SMOKE_PASSWORD"));
			if (!Store.Create(TEXT("dedicated-smoke-a"), Password) || !Store.Create(TEXT("dedicated-smoke-b"), Password)) return false;
		}
		return true;
	}
}
#endif
