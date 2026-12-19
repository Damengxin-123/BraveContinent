#include "MeadowSceneBase.h"
#include "MeadowScatter.h"

AMeadowBirchGrove::AMeadowBirchGrove()
{
    Kind=EMeadowSceneKind::Grove;LengthMeters=76.00f;WidthMeters=52.00f;LayoutSeed=609433;
}
#if WITH_EDITOR
void AMeadowBirchGrove::BuildLayout(FMeadowScatter& S) const
{
    TArray<FVector2D> Trunks;
    int32 Goal=FMath::RoundToInt(S.Area*.034*Density);
    for(int32 I=0;I<Goal*38 && Trunks.Num()<Goal;++I)
    {
        double X=S.Rand.FRandRange(-S.RX,S.RX),Y=S.Rand.FRandRange(-S.RY,S.RY);
        if(FMath::Square(X/S.RX)+FMath::Square(Y/S.RY)>1||FMath::Abs(Y-2.5*FMath::Sin(X*.14))<PathHalfWidth)continue;
        bool Ok=true;for(auto V:Trunks)if(FVector2D::DistSquared(V,{X,Y})<12.){Ok=false;break;}if(!Ok)continue;
        if(!S.Add(FString::Printf(TEXT("Trees/Trees_Summer/SM_BirchTree_%02d_Summer"),S.Rand.RandRange(1,7)),X,Y,S.Rand.FRandRange(.79,1.20),-.06,false))continue;
        Trunks.Add({X,Y}); if(S.Rand.FRand()<.54*DetailDensity)S.Patch(X+.64,Y+.18,0);
    }
    for(int I=0;I<FMath::RoundToInt(S.Area*.019*DetailDensity);++I)
    {
        double X=S.Rand.FRandRange(-S.RX,S.RX),Y=S.Rand.FRandRange(-S.RY,S.RY);
        if(FMath::Square(X/S.RX)+FMath::Square(Y/S.RY)<.96 && FMath::Abs(Y-2.5*FMath::Sin(X*.14))>FMath::Max(0.,double(PathHalfWidth)-.50))
            S.Patch(X,Y,I%4?1:2);
    }
    if(DetailDensity>0)AMeadowMushroomRing::PlaceCluster(S,-S.RX*.28,S.RY*.79,1.55,DetailDensity);
}
#endif
