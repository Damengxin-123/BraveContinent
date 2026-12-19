#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Containers/Ticker.h"

/** 本地回环双进程验收，仅由测试脚本显式启动，双方存档与正式角色隔离。 */
namespace LxMotionNetworkTest
{
	/** 服务端预先启用飞行和动作保持，客户端完成观察后才允许切换。 */
	struct FCheck
	{
		/** 用于本轮两个进程握手的临时目录。 */
		FString Directory;
		/** 当前进程身份。 */
		bool bServer = false;
		/** 最长等待时间起点。 */
		double Start = FPlatformTime::Seconds();
		/** 当前测试阶段。 */
		int32 Phase = 0;
		/** 与首个动作区别的唯一标识，不提供任何运行时能力。 */
		FGuid First;
		/** 服务端记录的验收角色。 */
		TWeakObjectPtr<ALxBaseCharacter> Hero;
		/** 复制的独立姿态实例，停用时按编号撤销。 */
		FGuid PoseId;

		/** 完成后正常退出本测试进程，不操作其他编辑器。 */
		bool Finish(bool bSuccess, const TCHAR* Reason)
		{
			UE_LOG(LogTemp, Display, TEXT("MOTION_NET_%s %d %s"), bSuccess ? TEXT("PASS") : TEXT("FAIL"), Phase, Reason);
			FPlatformMisc::RequestExitWithStatus(false, bSuccess ? 0 : 1);
			return false;
		}

		/** 使用文件仅同步测试步骤，不从对端传输任何角色数据。 */
		bool Signal(const TCHAR* Step) const
		{
			return FFileHelper::SaveStringToFile(TEXT("ok"), *(Directory / Step), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}

		/** 按真实世界、组件复制与动作广播推进验收。 */
		bool Tick(float DeltaTime)
		{
			if (FPlatformTime::Seconds() - Start > 175.00) return Finish(false, TEXT("等待事务同步超时"));
			if (!GEngine) return true;
			UWorld* World = nullptr;
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				auto* W = Context.World();
				if (W && W->IsGameWorld() && W->HasBegunPlay() && W->GetNetMode() == (bServer ? NM_DedicatedServer : NM_Client))
				{
					World = W;
					break;
				}
			}
			if (!World) return true;
			if (bServer)
			{
				if (Phase == 0)
				{
					auto* Class = LoadClass<ALxBaseCharacter>(nullptr, TEXT("/Game/项目内容/测试资产/架构测试/角色/测试角色.测试角色_C"));
					if (!Class) return Finish(false, TEXT("测试角色类未加载"));
					auto* Character = World->SpawnActor<ALxBaseCharacter>(Class, FVector(0.00, 0.00, 500.00), FRotator::ZeroRotator);
					if (!Character) return Finish(false, TEXT("服务器生成角色失败"));
					Hero = Character;
					Character->bAlwaysRelevant = true;
					Character->InitialCharacterInformation();
					// 引擎空关卡没有地面、玩家控制器或 AI 接管这个测试角色。
					auto* Move = Character->GetCharacterMovement();
					Move->bRunPhysicsWithNoController = true;
					Move->SetMovementMode(MOVE_Falling);
					auto* T = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
					FLxCharacterFlightConfig Flight;
					Flight.Speed = 7.25f;
					if (!T || !T->HasFeature(ELxCharacterFeature::MovementControl)) return Finish(false, TEXT("缺少移动控制"));
					if (!T->IsCharacterAlive()) return Finish(false, TEXT("角色未存活"));
					if (!T->TryStartFlight(Flight, Character)) return Finish(false, TEXT("飞行请求失败"));
					FLxMotionStateRequest Pose;
					Pose.Motion = ELxCharacterMotionType::Aim;
					Pose.Source = TEXT("联机姿态");
					PoseId = T->RequestMotionState(Pose);
					First = FGuid::NewGuid();
					if (!PoseId.IsValid() || !T->BeginDefendMotion(First)) return Finish(false, TEXT("初始动作失败"));
					Phase = 1;
					return true;
				}
				auto* T = Hero.IsValid() ? Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
				if (!T) return Finish(false, TEXT("服务器角色意外消失"));
				if (Phase == 1 && T->GetActionProgress() > 0.05f)
				{
					T->SetSkillActionPoseHeld(true);
					UE_LOG(LogTemp, Display, TEXT("MOTION_NET_READY %s %.2f"), *First.ToString(), T->GetActionProgress());
					if (!Signal(TEXT("ready"))) return Finish(false, TEXT("无法通知测试进程"));
					Phase = 2;
				}
				else if (Phase == 2 && FPaths::FileExists(Directory / TEXT("observed")))
				{
					T->EndDefendMotion(First);
					T->EndMotionState(PoseId);
					T->StopFlight(Hero.Get());
					Hero->GetCharacterMovement()->GravityScale = 0.00f;
					const auto Next = FGuid::NewGuid();
					if (!T->BeginDefendMotion(Next)) return Finish(false, TEXT("连续动作失败"));
					T->SetSkillActionPoseHeld(true);
					T->EndDefendMotion(First);
					UE_LOG(LogTemp, Display, TEXT("MOTION_NET_NEXT %s"), *Next.ToString());
					Phase = 3;
				}
				else if (Phase == 3 && FPaths::FileExists(Directory / TEXT("switched")))
				{
					T->EndDefendMotion(T->GetCurrentActionAnimationSignal().CastId);
					Phase = 4;
				}
				else if (Phase == 4 && FPaths::FileExists(Directory / TEXT("done")))
					return Finish(true, TEXT("专用服务器飞行、技能保持和切换已确认"));
				return true;
			}
			for (TActorIterator<ALxBaseCharacter> It(World); It; ++It)
			{
				auto* T = It->FindComponentByClass<ULxCharacterDataTransactionComponent>();
				if (!T || !T->HasFeature(ELxCharacterFeature::MovementManagement) ||
					!T->HasFeature(ELxCharacterFeature::MovementControl) || (Hero.IsValid() && Hero.Get() != *It)) continue;
				const auto S = T->GetCurrentActionAnimationSignal();
				bool bPose = false;
				for (const auto& State : T->GetMotionStates())
					if (State.Source == TEXT("联机姿态") && State.Signal.MotionType == ELxCharacterMotionType::Aim) bPose = true;
				if (Phase == 0 && bPose && T->IsFlying() && S.CastId.IsValid() && S.bHoldPose && T->GetActionProgress() > 0.05f &&
					FMath::IsNearlyEqual(It->GetCharacterMovement()->MaxFlySpeed, 725.00f, 0.01f))
				{
					Hero = *It;
					First = S.CastId;
					UE_LOG(LogTemp, Display, TEXT("MOTION_NET_READY %s %.2f"), *First.ToString(), T->GetActionProgress());
					if (!Signal(TEXT("observed"))) return Finish(false, TEXT("无法确认中途接入"));
					Phase = 1;
				}
				else if (Phase == 1 && !bPose && !T->IsFlying() && S.CastId.IsValid() && S.CastId != First && S.bHoldPose)
				{
					UE_LOG(LogTemp, Display, TEXT("MOTION_NET_NEXT %s"), *S.CastId.ToString());
					if (!Signal(TEXT("switched"))) return Finish(false, TEXT("无法确认连续动作"));
					Phase = 2;
				}
				else if (Phase == 2 && !S.CastId.IsValid() && !T->GetActionPlayback().StateId.IsValid())
				{
					if (!Signal(TEXT("done"))) return Finish(false, TEXT("无法确认结束"));
					return Finish(true, TEXT("客户端恢复保持姿势并同步后续动作"));
				}
			}
			return true;
		}
	};

	/** 仅测试构建注册命令。没有显式测试进程参数时不启动。 */
	static FAutoConsoleCommand Run(TEXT("Lx.Tests.MotionNetwork"), TEXT("启动隔离的角色运动联机验收"),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			FString GuidText;
			FGuid RunId;
			if (!FParse::Value(FCommandLine::Get(), TEXT("LxMotionRun="), GuidText) ||
				!FGuid::ParseExact(GuidText, EGuidFormats::Digits, RunId) || !FParse::Param(FCommandLine::Get(), TEXT("LxMenuIgnoreLegacy"))) return;
			auto Check = MakeShared<FCheck>();
			Check->bServer = IsRunningDedicatedServer();
			Check->Directory = FPaths::ProjectDir() / TEXT("Saved/Tests/Motion") / RunId.ToString(EGuidFormats::Digits);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Check](float Delta) { return Check->Tick(Delta); }), 0.03f);
		}));
}
#endif
