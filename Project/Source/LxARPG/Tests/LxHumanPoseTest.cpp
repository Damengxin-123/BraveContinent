#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedArrow.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "AIController.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"

#include "Misc/FileHelper.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/App.h"
#include "Engine/SceneCapture2D.h"
#include "AssetCompilingManager.h"

/** 在实际游戏世界驱动两种角色的移动和装备，记录逐帧骨骼，供持握回归检查。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxHumanPoseTest, "BraveContinent.Animation.HumanPose",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 独立生成男女角色，避免污染玩家存档。 */
bool FLxHumanPoseTest::RunTest(const FString& Parameters)
{
    const auto* Tables = LxCharacterRace::GetConfiguredManager();
    if (!Tables) return false;
    const_cast<ULxGameDataTablesManager*>(Tables)->LoadDataTables();
    for (const FString Name : {FString(TEXT("人类男性")), FString(TEXT("人类女性"))})
    {
        const auto Settings = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
            .CreateNavigation(false).CreateAISystem(false).EnableTraceCollision(true);
        UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        ON_SCOPE_EXIT
        {
            if (World->HasBegunPlay()) World->EndPlay(EEndPlayReason::Quit);
            World->DestroyWorld(false);
            GEngine->DestroyWorldContext(World);
        };
        World->InitializeActorsForPlay(FURL());
        /** 以米配置简易地面或挡墙。 */
        auto Box = [World](FVector CenterMeters, FVector SizeMeters)
        {
            auto* Block = World->SpawnActor<AStaticMeshActor>(CenterMeters * 100.0, FRotator::ZeroRotator);
            auto* Mesh = Block->GetStaticMeshComponent();
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
            Block->SetActorScale3D(SizeMeters);
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        };
        Box(FVector(0, 0, -0.50), FVector(20, 12, 1));
        auto* Class = LoadClass<ALxBaseCharacter>(nullptr, *FString::Printf(TEXT("/Game/项目内容/功能资产/角色资产/玩家角色资产/通用人形/%s.%s_C"), *Name, *Name));
        if (!TestNotNull(TEXT("正式可玩角色"), Class)) return false;
        auto* Hero = World->SpawnActor<ALxBaseCharacter>(Class, FVector(0, 0, 105), FRotator::ZeroRotator);

        if (!Hero) return false;
        World->BeginPlay();
        World->GetWorldSettings()->NotifyBeginPlay();
        Hero->InitialCharacterInformation();
        auto* Move = Hero->GetCharacterMovement();
        auto* Controller = World->SpawnActor<AAIController>();
        Controller->Possess(Hero);
        Move->SetMovementMode(MOVE_Walking);
        auto* Actions = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
        auto* Behavior = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
        auto* Animation = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
        auto* Equipment = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
        auto* Mesh = Hero->GetMesh();
        if (!Actions || !Behavior || !Animation || !Equipment || !Mesh) return false;
        FString Data;
        const FString Folder = FPaths::ProjectSavedDir() / TEXT("HumanPoseCheck");
        IFileManager::Get().MakeDirectory(*Folder,true);
        USceneCaptureComponent2D* Capture = nullptr;
        if (FApp::CanEverRender() && FParse::Param(FCommandLine::Get(), TEXT("HumanPoseFrames")))
        {
            FAssetCompilingManager::Get().FinishAllCompilation();
            Capture = World->SpawnActor<ASceneCapture2D>()->GetCaptureComponent2D();
            Capture->bCaptureEveryFrame = false;
            Capture->bCaptureOnMovement = false;
            Capture->ShowFlags.SetLighting(false);
            Capture->ShowFlags.SetMotionBlur(false);
            Capture->ShowFlags.SetTemporalAA(false);
            Capture->FOVAngle = 35.f;
            Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(Capture);
            Capture->TextureTarget->ClearColor = FLinearColor(0.08f,0.08f,0.08f,1.f);
            Capture->TextureTarget->RenderTargetFormat = RTF_RGBA8;
            Capture->TextureTarget->InitAutoFormat(680,680);
            Capture->TextureTarget->UpdateResourceImmediate(true);
            Capture->ShowFlags.SetPostProcessing(false);
            Capture->ShowFlags.SetTonemapper(false);
            Capture->ShowFlags.SetAtmosphere(false);
            Capture->ShowFlags.SetFog(false);
            Capture->CaptureSource = ESceneCaptureSource::SCS_BaseColor;
            Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        }
        /** 以固定帧率推进游戏，并读取最终网格骨骼和挂载模型。 */
        auto Step = [&](const TCHAR* Label, int Frames, float Speed = 0.f)
        {
            const FString Stage(Label);
            const bool Hammer = Stage==TEXT("hammer");
            const bool Staff = Stage==TEXT("long");
            double MaxError = 0.0;
            double MaxWrist = 0.0;
            constexpr float Dt = 1.f / 60.f;
            for (int I = 0; I < Frames; ++I)
            {
                if (Speed > 0.f)
                {
                    Move->MaxWalkSpeed = Speed * 100.f;
                    Move->Velocity = FVector(Speed * 100.f,0,0);
                    Hero->AddMovementInput(FVector::ForwardVector);
                }
                if (FString(Label)==TEXT("turn") && I<18)
                    Hero->SetActorRotation(FRotator(0, (I+1)*5, 0));
                Move->TickComponent(Dt, LEVELTICK_All, &Move->PrimaryComponentTick);
                static_cast<UActorComponent*>(Hero->FindComponentByClass<ULxCharacterMovementControlComponent>())->TickComponent(Dt, LEVELTICK_All, &Hero->FindComponentByClass<ULxCharacterMovementControlComponent>()->PrimaryComponentTick);
                static_cast<UActorComponent*>(Hero->FindComponentByClass<ULxCharacterMovementManagementComponent>())->TickComponent(Dt, LEVELTICK_All, &Hero->FindComponentByClass<ULxCharacterMovementManagementComponent>()->PrimaryComponentTick);
                Mesh->TickAnimation(Dt, false);
                Mesh->RefreshBoneTransforms();
                static_cast<UActorComponent*>(Hero->FindComponentByClass<ULxCharacterCombatManagementComponent>())->TickComponent(Dt, LEVELTICK_All, &Hero->FindComponentByClass<ULxCharacterCombatManagementComponent>()->PrimaryComponentTick);
                World->Tick(LEVELTICK_All, Dt);
                const FTransform Root = Hero->GetActorTransform();
                if (Hammer || Staff)
                {
                    const auto* Model = Actions->GetSlotMesh(0);
                    if (!Model) { AddError(TEXT("主手模型缺失")); return; }
                    const FVector Axis = Model->GetUpVector();
                    const FTransform R = Mesh->GetSocketTransform(TEXT("hand_r"));
                    const FTransform L = Mesh->GetSocketTransform(TEXT("hand_l"));
                    const FVector PalmR = R.TransformPosition(FVector(-0.07,0.02,0.00)*100.0);
                    const FVector PalmL = L.TransformPosition(FVector(0.07,-0.02,0.00)*100.0);
                    const FVector Expected = PalmR - Axis * ((Staff ? 0.21 : 0.13)*100.0);
                    MaxError = FMath::Max(MaxError, FVector::Distance(Expected,PalmL)*0.01);
                    const FQuat Rest = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton().GetRefBonePose()[Mesh->GetBoneIndex(TEXT("hand_r"))].GetRotation();
                    MaxWrist = FMath::Max(MaxWrist, FMath::RadiansToDegrees(Rest.AngularDistance(R.GetRelativeTransform(Mesh->GetSocketTransform(TEXT("lowerarm_r"))).GetRotation())));
                }
                if ((Staff || Stage==TEXT("short")) && I==55)
                {
                    const auto* Model = Actions->GetSlotMesh(0);
                    const FVector Aim = FRotator(Staff ? 25.0 : -15.0,0,0).Vector();
                    TestTrue(TEXT("施法时杖尖沿瞄准方向"),Model && (Model->GetUpVector() | Aim) > 0.999);
                }
                const bool Body = Stage==TEXT("walk") || Stage==TEXT("run") || Stage==TEXT("jump") || Stage==TEXT("turn");
                const bool Swing = Stage==TEXT("hammer") || Stage==TEXT("sword");
                const bool CastFrame = Stage==TEXT("short") || Stage==TEXT("long") || Stage==TEXT("block");
                if (Capture && ((Swing && (I==14 || I==31 || I==42 || I==72)) || (Body && I==19) || (CastFrame && I==39)))
                {
                    const FVector Focus = Root.TransformPosition(Body ? FVector::ZeroVector : FVector(30,0,34));
                    const FVector Eye = Focus + Root.TransformVectorNoScale(Body ? FVector(230,280,55) : FVector(145,185,45));
                    Capture->SetWorldLocationAndRotation(Eye,(Focus-Eye).Rotation());
                    Capture->ClearShowOnlyComponents();
                    Capture->ShowOnlyActorComponents(Hero, true);
                    for (int K : {0,1}) if (auto* Part = Actions->GetSlotMesh(K)) Capture->ShowOnlyComponent(Part);
                    Mesh->MarkRenderDynamicDataDirty();
                    World->SendAllEndOfFrameUpdates();
                    FAssetCompilingManager::Get().FinishAllCompilation();
                    Capture->CaptureScene();
                    FlushRenderingCommands();
                    UKismetRenderingLibrary::ExportRenderTarget(World,Capture->TextureTarget,Folder,Name+Stage+FString::FromInt(I)+TEXT(".png"));
                }
                Data += FString::Printf(TEXT("%s,%d,%d,%d"), Label, I, int(Animation->GetCurrentBaseAnimationSignal().AnimationType),
                    int(Animation->GetCurrentActionAnimationSignal().AnimationType));
                /** 将所有坐标变换到统一的角色空间，以米为单位记录。 */
                auto Record = [&](FTransform T)
                {
                    T = T.GetRelativeTransform(Root);
                    const FVector V = T.GetLocation() * 0.01;
                    const FQuat Q = T.GetRotation();
                    Data += FString::Printf(TEXT(",%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"),V.X,V.Y,V.Z,Q.X,Q.Y,Q.Z,Q.W);
                };
                for (auto B : {TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("pelvis"),TEXT("foot_l"),TEXT("foot_r"),TEXT("head"),TEXT("calf_l"),TEXT("calf_r")})
                    Record(Mesh->GetSocketTransform(B));
                for (int K : {0,1})
                {
                    auto* Visual = Actions->GetSlotMesh(K);
                    Record(Visual ? Visual->GetComponentTransform() : Root);
                }
                Data += TEXT("\n");
            }
            if (Staff || Hammer)
            {
                TestTrue(TEXT("双手同时贴合握柄，右手在前"),MaxError < 0.01);
                TestTrue(TEXT("持械腕部未反折"),MaxWrist < 65.0);
            }
        };
        Step(TEXT("idle"),30);
        Step(TEXT("walk"),70,1.65f);
        Step(TEXT("run"),48,3.75f);
        Step(TEXT("stop"),20);
        Step(TEXT("turn"),55);
        Behavior->HandleJumpInput(true);
        Step(TEXT("jump"),64);
        Behavior->HandleJumpInput(false);
        Hero->SetActorLocationAndRotation(FVector(0,0,105),FRotator::ZeroRotator);
        Behavior->SetAICombatEngaged(true);
        /** 从正式装备表选择实例，验证长柄法杖分支。 */
        auto Equip = [&](int Index, const TCHAR* Tag, bool Long = false)
        {
            auto* Item = Cast<ULxEquipment>(ULxItemBase::CreateItemObject(Hero, FLxItemQuote(FGameplayTag::RequestGameplayTag(FName(Tag)),1)));
            if (!Item) return false;
            if (FString(Tag).Contains(TEXT("法杖"))) TestEqual(TEXT("法杖握持类型"),Item->IsTwoHandedWeapon(),Long);
            AddInfo(FString::Printf(TEXT("%s %s 双手=%d"),*Name,Tag,Item->IsTwoHandedWeapon()));
            return Equipment->SetEquipmentItem(Equipment->GetEquipmentSlots()[Index],Item);
        };
        if (!Equip(0,TEXT("物品.装备.武器.剑.单手剑.村里最好的剑"))) return false;
        Step(TEXT("ready"),20);
        TestTrue(TEXT("单手挥砍"),Actions->BeginBasicAttack());
        Step(TEXT("sword"),80);
        Actions->EndBasicAttack();
        Step(TEXT("rest"),90);
        if (!Equip(0,TEXT("物品.装备.武器.战锤.雷鸣战锤"))) return false;
        Step(TEXT("ready2"),20);
        TestTrue(TEXT("双手挥砍"),Actions->BeginBasicAttack());
        Step(TEXT("hammer"),110);
        Actions->EndBasicAttack();
        Step(TEXT("rest2"),90);
        for (bool Long : {false,true})
        {
            if (!Equip(0,Long ? TEXT("物品.装备.武器.法杖.单手法杖.蓝晶法杖") : TEXT("物品.装备.武器.法杖.单手法杖.紫晶法杖"),Long)) return false;
            Step(Long ? TEXT("longready") : TEXT("shortready"),25);
            const auto FireId = FGameplayTag::RequestGameplayTag(TEXT("物品.技能.投射物.火球术"));
            Actions->AddSkillItemsByTagID({FireId});
            auto* Fire = Actions->FindSkillItemByTagID(FireId);
            auto* Casting = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
            auto Aim = FLxCharacterTestAccess::Aim(CastChecked<ALxPlayerCharacter>(Hero))->MakeAimSkillCastContext(Fire);
            Aim.bHasAimDirection = true;
            Aim.AimDirection = FRotator(Long ? 25.0 : -15.0,0,0).Vector();
            TestTrue(TEXT("施法"),Casting->StartHeldSkillItem(Fire,Aim));
            Step(Long ? TEXT("long") : TEXT("short"),80);
            Casting->StopHeldSkillCast(true);
            Step(Long ? TEXT("endlong") : TEXT("endshort"),90);
        }
        if (!Equip(0,TEXT("物品.装备.武器.剑.单手剑.村里最好的剑")) || !Equip(1,TEXT("物品.装备.副手.盾牌.卫兵盾"))) return false;
        Step(TEXT("guard"),20);
        Actions->SetBlocking(true);
        Step(TEXT("block"),45);
        Actions->SetBlocking(false);
        Step(TEXT("lower"),30);
        if (!FFileHelper::SaveStringToFile(Data,*(Folder/(Name+TEXT(".csv"))), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return false;
    }
    return true;
}
#endif
