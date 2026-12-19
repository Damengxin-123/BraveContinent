#include "MeadowSceneryLayout.h"

TArray<FMeadowSceneryPoint> UMeadowSceneryLayout::MakeLayout(FName Kind,int32 Seed)
{
    FRandomStream R(Seed);TArray<FMeadowSceneryPoint> Out;
    auto Add=[&](FString Mesh,double X,double Y,float Scale){
        auto& P=Out.AddDefaulted_GetRef();P.Mesh=MoveTemp(Mesh);P.Offset={X,Y};P.Scale=Scale;P.Yaw=R.FRandRange(-180,180);
    };
    if(Kind==TEXT("白桦林"))
    {
        const int32 Count=R.RandRange(108,145);
        for(int32 I=0;I<6000 && Out.Num()<Count;++I)
        {
            double X=R.FRandRange(-45,45),Y=R.FRandRange(-33,33);
            if(FMath::Square(X/45)+FMath::Square(Y/33)>1+.09*FMath::Sin(.22*Y) ||
               FMath::Abs(Y-5*FMath::Sin(.085*X))<4.4+1.2*FMath::Cos(.12*X)) continue;
            bool OK=true;for(const auto& P:Out) if(FVector2D::DistSquared(P.Offset,{X,Y})<14.44){OK=false;break;}
            if(OK) Add(FString::Printf(TEXT("Trees/Trees_Summer/SM_BirchTree_%02d_Summer"),R.RandRange(1,7)),X,Y,R.FRandRange(.77,1.23));
        }
    }
    else if(Kind==TEXT("花田"))
    {
        const double Phase=R.FRandRange(-1,1);
        for(int32 I=0;I<14000;++I)
        {
            double X=R.FRandRange(-35,35),Y=R.FRandRange(-22,22);
            if(FMath::Square(X/35)+FMath::Square(Y/22)>1+.10*FMath::Sin(X*.24+Y*.19) || FMath::Abs(Y-3.2*FMath::Sin(X*.14+Phase)-.1*X)<1.5)continue;
            double W=-1;
            for(const FVector4d L:{FVector4d(-18,-5,16,10),FVector4d(-6,10,14,9),FVector4d(11,-6,15,10),FVector4d(20,8,12,8)})
                W=FMath::Max(W,1-FMath::Square((X-L.X)/L.Z)-FMath::Square((Y-L.Y)/L.W));
            if(R.FRand()>FMath::Clamp(.16+.73*W+.08*FMath::Sin(X*.63+Y*.31),0.,.91))continue;
            float V=R.FRand();int32 F=V<.72?1:V<.89?8:V<.97?6:5;
            Add(FString::Printf(TEXT("Flowers/SM_Flower_%02d_%02d"),F,R.FRand()<.76?3:2),X,Y,R.FRandRange(.72,1.12));
        }
    }
    else if(Kind==TEXT("橡树苔石"))
    {
        Add(FString::Printf(TEXT("Trees/Trees_Summer/SM_OakTree_%02d_Summer"),R.RandRange(1,3)),-2,0,R.FRandRange(.9,1.06));
        Add(FString::Printf(TEXT("Trees/Trees_Summer/SM_OakTree_%02d_Summer"),R.RandRange(4,7)),-4.9,4.6,R.FRandRange(.66,.9));
        if(R.FRand()<.6)Add(TEXT("Trees/Trees_Summer/SM_OakTree_05_Summer"),-6,-3,.54);
        Add(FString::Printf(TEXT("Rocks/Rocks_Moss/SM_Rock_%02d_Summer"),R.RandRange(1,3)),2.9,.15,R.FRandRange(.86,1.1));
        for(int32 I=0;I<3;++I)Add(FString::Printf(TEXT("Rocks/Rocks_Moss/SM_Rock_%02d_Summer"),R.RandRange(4,11)),4+I+R.FRandRange(-.4,.4),-1.2-I*.8,R.FRandRange(.65,1.05));
    }
    else if(Kind==TEXT("林缘菌环"))
    {
        Add(FString::Printf(TEXT("Props/Props_Summer/SM_Stump_%02d_Summer"),R.RandRange(1,2)),0,0,R.FRandRange(.85,1.03));
        Add(FString::Printf(TEXT("Props/Props_Summer/SM_Log_%02d_Summer"),R.RandRange(1,2)),2.95,0,R.FRandRange(.72,.85));Out.Last().Yaw=R.FRandRange(65,100);
        for(int32 J=0;J<4;++J){double A=FMath::DegreesToRadians(65.+J*64+R.FRandRange(-9,9)),D=R.FRandRange(1.15,1.85);
            int32 N=R.RandRange(3,5);for(int32 I=0;I<N;++I){double B=A+R.FRandRange(-.15,.15),S=D+R.FRandRange(-.23,.23);
                Add(FString::Printf(TEXT("Mushrooms/Mushrooms_Summer/SM_Mushroom_%s_%02d_Summer"),R.FRand()<.55?TEXT("Red"):TEXT("Brown"),R.RandRange(1,10)),S*FMath::Cos(B),S*FMath::Sin(B),R.FRandRange(.77,1.14));}}
    }
    return Out;
}
