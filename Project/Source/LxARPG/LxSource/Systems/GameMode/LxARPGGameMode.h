// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LxARPGGameMode.generated.h"

/**
 * ARPG 游戏模式
 * 负责管理玩家生成、角色创建、重生等核心逻辑
 */
UCLASS()
class LXARPG_API ALxARPGGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:

	ALxARPGGameMode();

	/** 登录事件触发前确定主菜单阶段，阻止预览期间初始化正式玩家和写入存档。 */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	/** 查询当前世界是否仍在只读主菜单阶段。 */
	bool IsShowingMainMenu() const { return bShowingMainMenu; }

	/** 在同一个已运行世界启动选中会话，区域就绪后接管角色。 */
	bool BeginMenuSession();
	/** 保存完成后原地回到菜单，保留关卡和环境对象。 */
	void ReturnToMainMenu();

	/** 菜单发起的会话先等待角色位置周边加载，再启动关卡玩法。 */
	virtual void StartPlay() override;

	/** 推进正式会话的区域加载和角色恢复。 */
	virtual void Tick(float DeltaSeconds) override;
	
	/** 游戏开始 */
	virtual void BeginPlay() override;

    /** 在建立角色之前拒绝未开放、正在关闭或已满的局域网房间。 */
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	/** 玩家登录时调用 */
	virtual void PostLogin(APlayerController* NewPlayer) override;
	/** 控制器销毁前记录下线位置并提交地图，断线记录不会被下一次保存删除。 */
	virtual void Logout(AController* Exiting) override;

	/** 玩家重新生成 */
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** 玩家角色死亡处理 */
	UFUNCTION(BlueprintCallable, Category="ARPG|GameMode")
	virtual void HandlePlayerDeath(AController* DeadPlayer);

	/** 权威端将死亡角色送往复活点并恢复生命。 */
	bool TryRespawnPlayer(class ALxPlayerCharacter* Player);

	/** 创建玩家角色 */
	UFUNCTION(BlueprintCallable, Category="ARPG|GameMode")
	virtual APawn* SpawnPlayerCharacter(AController* NewPlayer);

	/** 获取当前地图带默认复活 ID 的点位。 */
	class ALxAIPointActor* GetDefaultRespawnPoint() const;
	/** 判断角色是否越过当前地形高度或远离露出海面的陆地。 */
	bool IsOutsidePlayableLand(const FVector& Location) const;
	/** 将点位地面坐标转换为适合指定角色胶囊的重生变换。 */
	FTransform GetRespawnTransform(const ACharacter* Character) const;
	/** 在权威端尝试将角色送回点位，成功后清除坠落速度。 */
	bool RecoverPlayer(class ALxPlayerCharacter* Player);

protected:
	/** 上次巡检后累计的游戏时间（秒）。 */
	float LandCheckElapsed = 0.00f;
	/** 专用服世界存档的累计秒数，角色档由账号服务独立提交。 */
	float DedicatedWorldSaveElapsed = 0.00f;
	/** 允许角色高出地形最高处的距离（米）。 */
	UPROPERTY(EditDefaultsOnly, Category="角色|复活", meta=(DisplayName="高空容差（米）", ClampMin="0.00", Units="m"))
	float HeightAllowanceMeters = 100.00f;
	/** 允许角色离开陆地的水平距离（米）。 */
	UPROPERTY(EditDefaultsOnly, Category="角色|复活", meta=(DisplayName="离岸容差（米）", ClampMin="1.00", Units="m"))
	float OffshoreAllowanceMeters = 120.00f;
	/** 有效陆地需高于的水面标高（米）。 */
	UPROPERTY(EditDefaultsOnly, Category="角色|复活", meta=(DisplayName="海平面标高（米）", Units="m"))
	float SeaLevelMeters = 0.00f;

	/** 单机场景测试使用临时角色，保持存档只读。 */
	bool bSceneTest = false;
	/** 当前世界停留在只读主菜单，环境照常运行。 */
	bool bShowingMainMenu = false;
	/** 当前正式关卡正在等待角色所在区域加载。 */
	bool bWaitingForMenuSession = false;
	/** 区域就绪后才允许蓝图或登录事件创建正式玩家。 */
	bool bSessionSpawnAllowed = false;

	/** 默认玩家Pawn类型 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="ARPG|Character")
	TSubclassOf<APawn> DefaultPlayerPawnClass;

};
