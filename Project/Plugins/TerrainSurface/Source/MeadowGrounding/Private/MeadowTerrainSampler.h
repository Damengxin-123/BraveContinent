#pragma once
#if WITH_EDITOR
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "LandscapeHeightfieldCollisionComponent.h"

/** 按 XY 选择实际加载的高度场组件，用自身高度包围盒取样，不依赖区域原来的 Z 坐标。 */
struct FMeadowTerrainSampler
{
    /** 仅保留相交的地形碰撞组件，建筑和正在生成的实例不参与地面命中。 */
    TArray<ULandscapeHeightfieldCollisionComponent*> Components;
    /** 收集采样区域内的地形碰撞。 */
    FMeadowTerrainSampler(UWorld* W,const FVector& Center,double Radius)
    {
        if(!W)return;
        for(TActorIterator<ALandscapeProxy> I(W);I;++I)
        {
            for(ULandscapeHeightfieldCollisionComponent* C:I->CollisionComponents)
            {
                if(!C||!C->IsRegistered())continue;
                const FBox B=C->Bounds.GetBox();
                if(Center.X+Radius>=B.Min.X && Center.X-Radius<=B.Max.X && Center.Y+Radius>=B.Min.Y && Center.Y-Radius<=B.Max.Y) Components.Add(C);
            }
        }
    }
    /** 在给定 XY 处取最高的真实地形命中，空洞及未加载区返回空值。 */
    TOptional<double> Height(const FVector& P) const
    {
        TOptional<double> Best;
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(MeadowGroundHeight),true);
        for(auto* C:Components)
        {
            FBox B=C->Bounds.GetBox();
            if(!B.ExpandBy(1.).IsInsideXY(P))continue;
            FHitResult H;
            if(C->LineTraceComponent(H,FVector(P.X,P.Y,B.Max.Z+200.),FVector(P.X,P.Y,B.Min.Z-200.),Q)
                && (!Best.IsSet()||Best.GetValue()<H.ImpactPoint.Z)) Best=H.ImpactPoint.Z;
        }
        return Best;
    }
};
#endif
