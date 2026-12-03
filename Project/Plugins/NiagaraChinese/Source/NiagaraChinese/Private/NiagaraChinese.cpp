#include "Modules/ModuleManager.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UObject/NameTypes.h"
#include "Misc/Paths.h"

// 注册 Niagara 内置脚本的双语显示名称。
class FNiagaraChineseModule final : public IModuleInterface
{
public:
    // 按脚本包路径注册翻译，避免影响项目里的同名脚本。
    virtual void StartupModule() override
    {
        const TCHAR* const Samples[][2] = {
            { TEXT("/Niagara/Modules/Update/Forces/GravityForce"), TEXT("重力") },
            { TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity"), TEXT("解算力和速度") }
        };

        for (const auto& Sample : Samples)
        {
            const FString Path(Sample[0]);
            const FString English = FName::NameToDisplayString(FPaths::GetCleanFilename(Path), false);
            FPolyglotTextData Entry(ELocalizedTextSourceCategory::Editor, TEXT("NiagaraChinese"), Path, English, TEXT("en"));
            const FString Bilingual = FString(Sample[1]) + TEXT(" (") + English + TEXT(")");
            Entry.AddLocalizedString(TEXT("zh-Hans"), Bilingual);
            Entry.AddLocalizedString(TEXT("zh-CN"), Bilingual);
            FTextLocalizationManager::Get().RegisterPolyglotTextData(Entry);
        }
    }
};

IMPLEMENT_MODULE(FNiagaraChineseModule, NiagaraChinese)
