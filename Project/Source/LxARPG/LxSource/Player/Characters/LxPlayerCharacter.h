#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Interaction/Interface/LxInteractionReceiverInterface.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxPlayerCharacter.generated.h"

class UCameraComponent;
class ULxManagedManufacturingModule;
class ULxCharacterSaveComponent;
class ULxInteractableComponent;
class ULxPlayerInteractionProbeComponent;
class ULxPlayerControlComponent;
class ULxPlayerInteractionModule;
class USpringArmComponent;
class ULxCompanionComponent;

/** 玩家角色，持有玩家移动、相机和交互管理组件。 */
UCLASS(Blueprintable, DisplayName="玩家角色")
class LXARPG_API ALxPlayerCharacter : public ALxBaseCharacter, public ILxInteractionReceiverInterface
{
	GENERATED_BODY()

public:

    /** 玩家主动检测交互范围，客户端本地玩家和服务器分别确认。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件|玩家操控", meta=(DisplayName="角色交互组件"))
    TObjectPtr<ULxPlayerInteractionProbeComponent> InteractionProbe;
	/** 创建玩家角色对象，并初始化玩家专属组件。 */
	ALxPlayerCharacter();
	/** 获取负责驾驶与骑乘的伙伴组件。 */
	UFUNCTION(BlueprintPure, Category="角色|伙伴", DisplayName="获取伙伴组件")
	ULxCompanionComponent* GetCompanionComponent() const { return CompanionComponent; }
	/** 在引擎销毁越过世界底界的角色前尝试回到本地图复活点。 */
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;

	/** 获取本次会话选择的角色配置标签，用于存档采集和蓝图身份判断。 */
	UFUNCTION(BlueprintPure, Category="角色|存档", DisplayName="获取角色配置ID")
	FGameplayTag GetCharacterConfigID() const { return CharacterConfigID; }

	/** 由存档恢复会话配置身份，避免相同角色类的多个配置在再次保存时串档。 */
	void SetCharacterConfigIDForSession(FGameplayTag InConfigID) { CharacterConfigID = InConfigID; }

	/** 初始化玩家角色专属组件。 */
	virtual void InitialCharacterInformation() override;
	/** 妖精的翼姿随飞行状态更新，其余角色沿用原有 Tick。 */
	virtual void Tick(float DeltaSeconds) override;

	/** 在内容模块关闭前缓存角色数据，再解除存档管理模块注册。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 获取角色在当前区域的野外感知倍率。 */
	UFUNCTION(BlueprintPure, Category="角色|种族", meta=(DisplayName="获取野外感知倍率"))
	float GetWildSenseMultiplier() const;
	/** 判断当前生命值是否已经低于半血。 */
	bool IsBelowHalfHealth() const;
	/** 响应实际命中，使用既有临时属性包维护种族充能。 */
	void RecordAncestryHit(FGameplayTag SkillID);
	/** 解除操控前退出驾驶和休息。 */
	virtual void UnPossessed() override;
	/** 重新被服务端控制器占有时刷新本地订阅。 */
	virtual void PossessedBy(AController* NewController) override;
	/** 客户端拿到本地控制权后再注册动作。 */
	virtual void PawnClientRestart() override;
	/** 连接角色业务模块和输入源，重复执行不增加监听。 */
	void RefreshControlBindings();
	/** 休息或驾驶时忽略网络途中排队的转身请求。 */
	virtual void ServerSetCharacterRotation_Implementation(FRotator InRotation) override;

	/** 获取负责查询并恢复本地玩家记录的存档组件。 */
	UFUNCTION(BlueprintPure, Category="角色|存档", DisplayName="获取玩家存档组件")
	ULxCharacterSaveComponent* GetCharacterSaveComponent() const { return CharacterSaveComponent; }

	UFUNCTION(BlueprintCallable, Category="角色|相机", DisplayName="获取相机弹簧臂")
	USpringArmComponent* GetCameraBoom() const { return m_pCameraBoom; }

	UFUNCTION(BlueprintCallable, Category="角色|相机", DisplayName="获取跟随相机")
	UCameraComponent* GetFollowCamera() const { return m_pFollowCamera; }

	/** 获取仅发布本地控制输入的组件。 */
	UFUNCTION(BlueprintCallable, Category="组件|玩家操控", DisplayName="获取玩家控制输入组件")
	ULxPlayerControlComponent* GetPlayerControlComponent() const { return m_pPlayerControlComponent; }

	virtual void ReceiveInteractableComponent_Implementation(ULxInteractableComponent* InInteractableComponent) override;
	virtual void RemoveInteractableComponent_Implementation(ULxInteractableComponent* InInteractableComponent) override;

protected:
	/** 玩家持有的伙伴组件，驾驶时保留玩家控制器和镜头。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|伙伴", DisplayName="伙伴组件")
	TObjectPtr<ULxCompanionComponent> CompanionComponent;

    /** 在读档之前建立新角色默认内容；已有存档随后整体恢复，避免重复发放。 */
    virtual void InitializeDefaultGameplayContent() {}

    /** 妖精左翼，沿用可玩角色蓝图中的资产引用。 */
    UPROPERTY(EditDefaultsOnly, Category="种族|外观", meta=(DisplayName="妖精左翼"))
    TObjectPtr<class UStaticMesh> FairyLeftWingMesh;
    /** 妖精右翼，沿用可玩角色蓝图中的资产引用。 */
    UPROPERTY(EditDefaultsOnly, Category="种族|外观", meta=(DisplayName="妖精右翼"))
    TObjectPtr<UStaticMesh> FairyRightWingMesh;
    /** 半兽人耳部或兽人狼首的可选模型。 */
    UPROPERTY(EditDefaultsOnly, Category="种族|外观", meta=(DisplayName="兽裔头部模型"))
    TObjectPtr<UStaticMesh> BeastHeadMesh;
    /** 随人形骨盆移动的兽尾。 */
    UPROPERTY(EditDefaultsOnly, Category="种族|外观", meta=(DisplayName="兽尾模型"))
    TObjectPtr<UStaticMesh> BeastTailMesh;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FLxCharacterTestAccess;
#endif
	friend class ULxCharacterDataTransactionComponent;
	/** 角色内部交互入口。 */
	ULxPlayerInteractionModule* GetPlayerInteractionComponent() const;
	/** 内部制造入口。 */
	ULxManagedManufacturingModule* GetItemManufacturingComponent() const;
    /** 配置妖精的小体型和翼面外观。 */
    void InitializeFairyAppearance();
    /** 复用现有骨架挂点安装兽裔头部和尾部。 */
    void InitializeBeastAppearance();
    /** 清理到期的临时充能效果。 */
    void ClearAncestryCharge();
    /** 半兽人的连续命中计数。 */
    int32 ConsecutiveAncestryHits = 0;
    /** 最近一次连续命中的游戏时刻。 */
    double LastAncestryHitTime = -100.00;
    /** 种族充能效果的到期计时器。 */
    FTimerHandle AncestryChargeTimer;
    /** 用于判定城内、城外的场景范围。 */
    mutable TWeakObjectPtr<class ALxSceneSpawner> AncestrySenseRegion;
    /** 角色实例的左翼外观。 */
    UPROPERTY(Transient)
    TObjectPtr<class UStaticMeshComponent> FairyLeftWing;
    /** 角色实例的右翼外观。 */
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> FairyRightWing;

protected:


	/** 本次会话的配置身份由新建或加载流程设置，不写入角色蓝图默认值。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="角色|存档", DisplayName="角色配置ID")
	FGameplayTag CharacterConfigID;

	/** 角色存档适配组件，在全部角色内容初始化后才注册并恢复数据。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色|存档", DisplayName="玩家存档组件")
	TObjectPtr<ULxCharacterSaveComponent> CharacterSaveComponent;

	/** 本地玩家输入源，业务由订阅者执行。 */
	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category="组件|玩家操控", DisplayName="玩家控制输入组件")
	TObjectPtr<ULxPlayerControlComponent> m_pPlayerControlComponent;

	/** 相机弹簧臂组件，用于控制跟随相机距离和旋转继承。 */
	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category="组件|相机", DisplayName="相机弹簧臂")
	TObjectPtr<USpringArmComponent> m_pCameraBoom;

	/** 跟随相机组件，用于提供玩家角色视角。 */
	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category="组件|相机", DisplayName="跟随相机")
	TObjectPtr<UCameraComponent> m_pFollowCamera;
};
