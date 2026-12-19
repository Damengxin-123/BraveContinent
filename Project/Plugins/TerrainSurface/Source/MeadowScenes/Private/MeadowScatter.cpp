#include "MeadowScatter.h"
#if WITH_EDITOR
void FMeadowScatter::Grass(double X,double Y,double H)
{
    Add(TEXT("Grass/Grass_Summer/SM_Grass_01_Summer_03"),X,Y,Rand.FRandRange(.62,.98),H,true);
}
void FMeadowScatter::Patch(double X,double Y,int32 Type)
{
    const FString Soil=TEXT("/Game/项目内容/勇者大陆/PCG景观/地表网格/");
    const double S=Rand.FRandRange(.77,1.19);const double Yaw=Rand.FRandRange(-180,180);
    const TCHAR* N=Type==0?TEXT("根旁土包"):Type==1?TEXT("偏心草皮"):TEXT("林缘叶堆");
    if(!Add(Soil+N,X,Y,S,-.025,true,Yaw))return;
    // 草根跟随同一土包的高度轮廓，顶端偏向土包一侧。
    int32 K=Type==2?1:Rand.RandRange(3,6);
    for(int32 J=0;J<K;++J)
    {
        const double LX=S*Rand.FRandRange(-.50,.36),LY=S*Rand.FRandRange(-.32,.30);
        const double R=FMath::DegreesToRadians(Yaw);
        const double Height=Type==0?.31:Type==1?.17:.10;
        Grass(X+LX*FMath::Cos(R)-LY*FMath::Sin(R),Y+LX*FMath::Sin(R)+LY*FMath::Cos(R),S*Height*.70-.035);
    }
}
#endif
