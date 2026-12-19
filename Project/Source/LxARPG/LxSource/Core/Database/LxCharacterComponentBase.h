// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "LxComponentBase.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterFeature.h"
#include "LxCharacterComponentBase.generated.h"

class ALxBaseCharacter;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), Blueprintable, DisplayName="角色组件基类")
class LXARPG_API ULxCharacterComponentBase : public ULxComponentBase
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	ULxCharacterComponentBase(){};

	/** 返回本组件固定提供的角色功能，默认不参与功能注册。 */
	virtual ELxCharacterFeature GetCharacterFeature() const { return ELxCharacterFeature::None; }

	/** 随引擎组件注册，将功能登记到所属角色的事务接口。 */
	virtual void OnRegister() override;

	/** 随引擎组件注销，解除本组件的功能登记。 */
	virtual void OnUnregister() override;

protected:
	ALxBaseCharacter* GetCharacterOwner() const;
};
