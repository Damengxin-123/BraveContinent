#include "MeadowSceneBase.h"
#include "MeadowScatter.h"

AMeadowFlowerField::AMeadowFlowerField()
{
    Kind=EMeadowSceneKind::Flowers;LengthMeters=54.00f;WidthMeters=34.00f;LayoutSeed=609464;
}
#if WITH_EDITOR
void AMeadowFlowerField::BuildLayout(FMeadowScatter& S) const
{
    for(int I=0;I<FMath::RoundToInt(S.Area*2.95*Density);++I)
    {
        double X=S.Rand.FRandRange(-S.RX,S.RX),Y=S.Rand.FRandRange(-S.RY,S.RY);
        const double V=X/S.RX,U=Y/S.RY;
        if(V*V+U*U>1. || FMath::Abs(U-.23*FMath::Sin(4*V))<GapFraction)continue;
        const double Band=.59+.29*FMath::Sin(8*V+2*U)+.16*FMath::Cos(9*U-V);
        if(S.Rand.FRand()>Band)continue;
        int F=S.Rand.FRand()<.77?1:S.Rand.FRand()<.6?8:6;
        S.Add(FString::Printf(TEXT("Flowers/SM_Flower_%02d_%02d"),F,S.Rand.FRand()<.72?3:2),X,Y,S.Rand.FRandRange(.71,1.1),-.015,true);
    }
    for(int I=0;I<int(S.Area*.013*DetailDensity);++I) {double X=S.Rand.FRandRange(-S.RX*.75,S.RX*.75),Y=S.Rand.FRandRange(-S.RY*.8,S.RY*.8);if(FMath::Abs(Y)>.15*S.RY)S.Patch(X,Y,1);}
}
#endif
