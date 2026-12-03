#pragma once

#include "GameFramework/Actor.h"
#include "LxSceneElementActor.generated.h"

/** 场景辅助对象的公共父类，统一收起 Actor 通用设置，保留变换和子类的业务参数。 */
UCLASS(Abstract, BlueprintType, Blueprintable, ClassGroup=(LxARPG),
	HideCategories=(Activation, Actor, AssetUserData, Collision, ComponentReplication, ComponentTick,
		Cooking, DataLayers, Events, HLOD, Input, Layers, LevelInstance, Lighting, LOD, Mobility,
		Navigation, Networking, Physics, RayTracing, Rendering, Replication, Tags, Tick, WorldPartition),
	meta=(DisplayName="场景组件基类"))
class LXARPG_API ALxSceneElementActor : public AActor
{
	GENERATED_BODY()
};
