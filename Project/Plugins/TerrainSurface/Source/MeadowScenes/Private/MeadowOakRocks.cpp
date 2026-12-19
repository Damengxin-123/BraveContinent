#include "MeadowSceneBase.h"
#include "MeadowScatter.h"

AMeadowOakRocks::AMeadowOakRocks()
{
    Kind=EMeadowSceneKind::Rocks;LengthMeters=27.00f;WidthMeters=17.00f;LayoutSeed=609495;
}
#if WITH_EDITOR
void AMeadowOakRocks::BuildLayout(FMeadowScatter& S) const
{
    int Groups=FMath::Clamp(FMath::RoundToInt(S.Area/185.*Density),1,GroupLimit);
    for(int I=0;I<Groups;++I)
    {
        double X=(I+.5)/Groups*S.RX*1.45-S.RX*.725,Y=S.Rand.FRandRange(-S.RY*.33,S.RY*.33);
        S.Add(FString::Printf(TEXT("Trees/Trees_Summer/SM_OakTree_%02d_Summer"),S.Rand.RandRange(1,3)),X-2,Y,S.Rand.FRandRange(.82,1.04),-.07,false);
        S.Add(TEXT("Trees/Trees_Summer/SM_OakTree_05_Summer"),X-3.3,Y+3.7,.73,-.05,false);
        S.Add(TEXT("Rocks/Rocks_Moss/SM_Rock_01_Summer"),X+2,Y,.90,-.30,true);
        for(int J=0;J<3;++J)S.Add(FString::Printf(TEXT("Rocks/Rocks_Moss/SM_Rock_%02d_Summer"),S.Rand.RandRange(4,10)),X+3.2+J*.72,Y-J*.64,S.Rand.FRandRange(.64,.95),-.12,true);
        if(DetailDensity>0){S.Patch(X-1.2,Y+.2,0);S.Patch(X+2,Y-1.5,1);}
    }
}
#endif
