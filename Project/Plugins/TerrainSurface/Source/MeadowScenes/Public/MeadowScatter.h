#pragma once
#if WITH_EDITOR
#include "CoreMinimal.h"
/** 一次编辑器生成的局部上下文，所有回调仅在本次生成期间有效。 */
struct MEADOWSCENES_API FMeadowScatter
{
    /** 预设固定种子的随机流。 */ FRandomStream& Rand;
    /** 水平半长，以米计。 */ double RX;
    /** 水平半宽，以米计。 */ double RY;
    /** 区域椭圆面积，单位为平方米。 */ double Area;
    /** 发出一个网格实例请求，接受路径、局部坐标、缩放、埋深、初始倾斜和指定朝向。 */
    TFunctionRef<bool(const FString&,double,double,double,double,bool,double)> Place;
    /** 子类提交网格并获取贴地成功状态。 */
    bool Add(const FString& Path,double X,double Y,double S,double Lift,bool Tilt,double Yaw=-9999.){return Place(Path,X,Y,S,Lift,Tilt,Yaw);}
    /** 在土包或草皮表面放置细草。 */ void Grass(double X,double Y,double H);
    /** 放置根旁土包、偏心草皮或落叶堆，并使细草使用同一局部参考系。 */
    void Patch(double X,double Y,int32 Type);
};
#endif
