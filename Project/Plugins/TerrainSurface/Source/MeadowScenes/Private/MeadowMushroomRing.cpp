#include "MeadowSceneBase.h"
#include "MeadowScatter.h"

AMeadowMushroomRing::AMeadowMushroomRing()
{
    Kind=EMeadowSceneKind::Fungi;LengthMeters=14.00f;WidthMeters=12.00f;LayoutSeed=609526;
}
#if WITH_EDITOR
void AMeadowMushroomRing::PlaceCluster(FMeadowScatter& S,double X,double Y,double Radius,float Details)
{
    S.Add(TEXT("Props/Props_Summer/SM_Stump_01_Summer"),X,Y,.88,-.07,true);
    S.Add(TEXT("Props/Props_Summer/SM_Log_01_Summer"),X+2.4,Y+.9,.82,-.07,true,72);
    if(Details>0)S.Patch(X+1.05,Y+.64,2);
    for(int J=0;J<13;++J){const double R=(45+J*20+S.Rand.FRandRange(-8,8))*UE_PI/180;
        S.Add(FString::Printf(TEXT("Mushrooms/Mushrooms_Summer/SM_Mushroom_%s_%02d_Summer"),J%3?TEXT("Red"):TEXT("Brown"),S.Rand.RandRange(1,9)),X+Radius*FMath::Cos(R),Y+(Radius*1.35/1.55)*FMath::Sin(R),S.Rand.FRandRange(.75,1.21),-.015,true);}
}
void AMeadowMushroomRing::BuildLayout(FMeadowScatter& S) const
{
    PlaceCluster(S,0,0,RingRadius,DetailDensity);
    if(S.RX>11 && S.RY>7 && Density>=1){PlaceCluster(S,S.RX*.6,S.RY*.5,RingRadius,DetailDensity);}
}
#endif
