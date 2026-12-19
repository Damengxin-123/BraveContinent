#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedProfessionModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"

/** 回归职业的权威修改、复制注册和客户端展示通知，使用独立临时角色。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxProfessionMigrationTest,"BraveContinent.Migration.ProfessionAuthorityAndSnapshot",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FLxProfessionMigrationTest::RunTest(const FString& Parameters)
{
    const ULxGameDataTablesManager* Defaults=LxCharacterRace::GetConfiguredManager();
    if (!TestNotNull(TEXT("测试数据入口"),Defaults)) return false;
    const_cast<ULxGameDataTablesManager*>(Defaults)->LoadDataTables();
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ALxBaseCharacter* Server=World->SpawnActor<ALxBaseCharacter>(FVector::ZeroVector,FRotator::ZeroRotator,Params);
    ALxBaseCharacter* Client=World->SpawnActor<ALxBaseCharacter>(FVector(1000,0,0),FRotator::ZeroRotator,Params);
    Server->InitialCharacterInformation(); Client->InitialCharacterInformation(); Client->SetRole(ROLE_SimulatedProxy);
    // 仅复制测试需要访问真实的网络子对象，运行时调用统一走事务接口。
    auto* ServerItems = Server->FindComponentByClass<ULxCharacterItemManagementComponent>();
    auto* ClientItems = Client->FindComponentByClass<ULxCharacterItemManagementComponent>();
    auto* ServerModule = FindObject<ULxManagedProfessionModule>(ServerItems, TEXT("职业模块"));
    auto* ClientModule = FindObject<ULxManagedProfessionModule>(ClientItems, TEXT("职业模块"));
    if (!ServerModule || !ClientModule) return false;
    const FGameplayTag Profession=FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.测试法师"));
    const FGameplayTag Wisdom=FGameplayTag::RequestGameplayTag(TEXT("属性.能力值.智慧"));
    TestTrue(TEXT("职业子对象已注册复制"),ServerItems->IsReplicatedSubObjectRegistered(ServerModule));
    TestFalse(TEXT("客户端不能直接学习"),ClientModule->LearnProfession(Profession));
    TestFalse(TEXT("客户端不能绕过要求赋予职业"),ClientModule->GrantProfession(Profession,3));
    TestTrue(TEXT("权威请求可以学习"),Server->FindComponentByClass<ULxCharacterDataTransactionComponent>()->RequestLearnProfession(Profession));
    TestFalse(TEXT("重复请求不重复授予"),Server->FindComponentByClass<ULxCharacterDataTransactionComponent>()->RequestLearnProfession(Profession));
    FProperty* Property=FindFProperty<FProperty>(ULxManagedProfessionModule::StaticClass(),TEXT("LearnedProfessions"));
    TestTrue(TEXT("职业快照带复制标记"),Property && Property->HasAnyPropertyFlags(CPF_Net));
    float Before=0,After=0; Client->FindComponentByClass<ULxCharacterDataTransactionComponent>()->QueryCharacterAttributeValue(Wisdom,Before);
    if (Property)
    {
        Property->CopyCompleteValue_InContainer(ClientModule,ServerModule);
        ClientModule->ProcessEvent(ClientModule->FindFunctionChecked(TEXT("OnRep_LearnedProfessions")),nullptr);
        FLxProfessionRuntimeData Runtime;
        TestTrue(TEXT("客户端可读取同步职业"),ClientModule->GetProfessionRuntimeData(Profession,Runtime));
        TestEqual(TEXT("同步等级"),Runtime.Level,1);
        Client->FindComponentByClass<ULxCharacterDataTransactionComponent>()->QueryCharacterAttributeValue(Wisdom,After);
        TestEqual(TEXT("复制通知不在客户端再次结算属性"),After,Before);
        ClientModule->AddProfessionExperienceByType(ELxProfessionType::Combat,500.00f);
        ClientModule->GetProfessionRuntimeData(Profession,Runtime);
        TestEqual(TEXT("客户端不能自行增加职业经验"),Runtime.Experience,0.00f);
    }
    Client->SetRole(ROLE_Authority);
    World->DestroyWorld(false); GEngine->DestroyWorldContext(World);
    return true;
}
#endif
