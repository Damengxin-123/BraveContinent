#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "LxMainMenuSettings.generated.h"

class ALxPlayerCharacter;
class AGameModeBase;
class UAnimSequence;
class UWorld;
class UDataLayerAsset;
class ULxMainMenuWidget;
class ULxPauseMenuWidget;
class ULxLANPanelWidget;
class ULxAccountLoginWidget;

/** 主菜单、初始角色与场景展示的项目配置。 */
UCLASS(config=Game, defaultconfig, DisplayName="主菜单设置")
class LXARPG_API ULxMainMenuSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	/** 保持资源绑定为空，等待本项目配置对应界面与游戏入口。 */
	ULxMainMenuSettings();
	/** 提供完整布局的主菜单控件蓝图，必须继承主菜单逻辑基类。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|界面", DisplayName="主菜单界面类型")
	TSoftClassPtr<ULxMainMenuWidget> MenuWidgetClass;
	/** 启动游戏后先完成账号登录和角色下载。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|登录", DisplayName="要求账号登录")
	bool bRequireAccountLogin = false;
	/** 登录服务器前缀，本机可使用回环 HTTP。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|登录", DisplayName="登录服务器地址")
	FString LoginServerAddress = TEXT("http://127.0.0.1:17880");
	/** 好友可达的地址和 UDP 端口，留空发布本机网卡地址和实际监听端口。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|联机", DisplayName="好友联机地址")
	FString FriendHostEndpoint;
	/** 配置后主菜单的进入游戏按钮连接指定的专用服。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|联机", DisplayName="专用服务器地址")
	FString DedicatedServerAddress;
	/** 专用服自身的 HTTP 账号入口，绑定到回环地址。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|联机", DisplayName="专用服账号 HTTP 端口", meta=(ClampMin="1", ClampMax="65535"))
	int32 DedicatedAccountHttpPort = 17880;
	/** 专用服读取的原 SQLite 数据库，留空使用 Saved/LoginServer/accounts.db。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|联机", DisplayName="专用服账号数据库")
	FString DedicatedAccountDatabase;
	/** 登录页控制布局的蓝图类。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|登录", DisplayName="登录界面类型")
	TSoftClassPtr<ULxAccountLoginWidget> LoginWidgetClass;
	/** 游戏中按 Esc 打开的暂停菜单蓝图。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|界面", DisplayName="暂停菜单界面类型")
	TSoftClassPtr<ULxPauseMenuWidget> PauseMenuWidgetClass;
	/** 局域网主机列表和访客管理共用的中文控件蓝图。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|联机", DisplayName="局域网窗口类型")
	TSoftClassPtr<ULxLANPanelWidget> LANPanelWidgetClass;
	/** 独立存档目录前缀，与旧单槽文件并存。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|存档", DisplayName="目录前缀")
	FString SavePrefix = TEXT("LxARPG_Profiles");
	/** 菜单展示与正式游玩共用的唯一总关卡，各地图档只切换其中的单位状态。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|场景", DisplayName="总关卡")
	TSoftObjectPtr<UWorld> DefaultLevel;
	/** 首次启动自动创建旅人时使用的角色配置标签；未设置时仅允许默认角色类唯一匹配。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|角色", DisplayName="默认角色配置ID")
	FGameplayTag DefaultCharacterConfigID;
	/** 仅用于兼容没有种族和角色类的旧档；新建角色通过数据表管理器的角色种族表选择类型。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|角色", DisplayName="默认角色类型")
	TSoftClassPtr<ALxPlayerCharacter> DefaultCharacter;
	/** 仅保留旧配置的反序列化兼容；启动与返回菜单统一使用总关卡。 */
	UPROPERTY(BlueprintReadOnly, config, Category="主菜单|兼容", DisplayName="旧菜单入口关卡")
	TSoftObjectPtr<UWorld> MenuLevel;
	/** 正式进入游戏所使用的游戏模式，通常配置项目现有蓝图。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|流程", DisplayName="正式游戏模式")
	TSoftClassPtr<AGameModeBase> GameplayMode;
	/** 可选待机序列，必须兼容角色骨架；不设置时保持角色参考姿势。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|角色", DisplayName="展示待机动画")
	TSoftObjectPtr<UAnimSequence> IdleAnimation;
	/** 预览需要激活的环境数据层，不依赖关卡蓝图开始事件。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|场景", DisplayName="预览环境数据层")
	TArray<TSoftObjectPtr<UDataLayerAsset>> PreviewDataLayers;
	/** 镜头距角色的距离，单位厘米。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|镜头", DisplayName="镜头距离", meta=(ClampMin="100"))
	float CameraDistance = 560.f;
	/** 镜头朝向的角色高度，单位厘米。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|镜头", DisplayName="镜头目标高度")
	float CameraHeight = 0.f;
	/** 目标点的横向偏移，让角色位于画面右侧。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|镜头", DisplayName="画面横向偏移")
	float CameraOffset = 90.f;
	/** 等待目标区域流送的最大秒数。 */
	UPROPERTY(EditAnywhere, config, Category="主菜单|场景", DisplayName="场景加载超时", meta=(ClampMin="5"))
	float StreamingTimeout = 45.f;
};
