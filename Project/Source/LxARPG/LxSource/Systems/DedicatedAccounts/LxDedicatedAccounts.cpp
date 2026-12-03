#include "LxDedicatedAccounts.h"
#include "Features/IModularFeatures.h"
#include "Modules/ModuleManager.h"

namespace
{
	/** 查找当前进程中注册的专用服账号实现。 */
	ILxDedicatedAccountBackend* FindBackend()
	{
		auto& Features = IModularFeatures::Get();
		const FName Name = ILxDedicatedAccountBackend::FeatureName();
		return Features.IsModularFeatureAvailable(Name) ? &Features.GetModularFeature<ILxDedicatedAccountBackend>(Name) : nullptr;
	}
}

bool LxDedicatedAccounts::Start(int32 Port, const FString& DatabasePath)
{
	auto* Backend = FindBackend();
	if (!Backend)
	{
		FModuleManager::Get().LoadModule(TEXT("LxDedicatedAccountRuntime"));
		Backend = FindBackend();
	}
	return Backend && Backend->Start(Port, DatabasePath);
}

bool LxDedicatedAccounts::IsRunning()
{
	auto* Backend = FindBackend();
	return Backend && Backend->IsRunning();
}

void LxDedicatedAccounts::Stop()
{
	if (auto* Backend = FindBackend()) Backend->Stop();
}

bool LxDedicatedAccounts::Redeem(FString Ticket, FLxAccountCompletion Completion)
{
	auto* Backend = FindBackend();
	return Backend && Backend->Redeem(MoveTemp(Ticket), MoveTemp(Completion));
}

bool LxDedicatedAccounts::Save(FString Session, int64 Revision, FString Archive, bool bFinal, FLxAccountCompletion Completion)
{
	auto* Backend = FindBackend();
	return Backend && Backend->Save(MoveTemp(Session), Revision, MoveTemp(Archive), bFinal, MoveTemp(Completion));
}

bool LxDedicatedAccounts::Renew(FString Session, FLxAccountCompletion Completion)
{
	auto* Backend = FindBackend();
	return Backend && Backend->Renew(MoveTemp(Session), MoveTemp(Completion));
}

void LxDedicatedAccounts::Release(FString Session)
{
	if (auto* Backend = FindBackend()) Backend->Release(MoveTemp(Session));
}
