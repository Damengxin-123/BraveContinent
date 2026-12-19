#pragma once

#include "CoreMinimal.h"

/** 同一逻辑区域按最近玩家决定更新频率，表现层仍由客户端独立处理。 */
enum class ELxHeat : uint8 { Near, Normal, Far, Sleeping };

/** 只有等级改变时才需要重新订阅业务时间。 */
DECLARE_DELEGATE_OneParam(FLxHeatChanged, ELxHeat);

/** 固定营地与场景管理区域的空间索引，运行时移动区域需重新登记。 */
class LXARPG_API FLxHotspotGrid
{
public:
    /** 登记固定区域；坐标为引擎世界位置，半径以米计，首次采样前按近处处理。 */
    uint64 Watch(UObject* Owner, FVector Center, double RadiusMeters, FLxHeatChanged Changed);
    /** 撤销当前世界中的区域及其待降级记录。 */
    void Forget(uint64 Id);
    /** 只访问玩家周围的网格及上次仍在活动的区域。 */
    void Refresh(TConstArrayView<FVector> Sources, double Now);
    /** 回收已卸载且未主动注销的区域。 */
    void Prune();
    /** 计算最近热点到圆形区域边界的距离并应用进出滞回。 */
    static ELxHeat Classify(double DistanceMeters, ELxHeat Previous);

private:
    /** 单个管理对象的空间信息。 */
    struct FArea
    {
        /** 对象失效时不再触发通知。 */
        TWeakObjectPtr<UObject> Owner;
        /** 区域中心的引擎坐标。 */
        FVector Center;
        /** 覆盖的半径，单位米。 */
        double Radius;
        /** 等级变化接收方。 */
        FLxHeatChanged Changed;
        /** 当前生效的等级。 */
        ELxHeat Heat = ELxHeat::Near;
        /** 进入更远区域的起始游戏秒，负数表示未等待。 */
        double OutsideSince = -1.00;
    };
    /** 递增句柄用于防止旧引用误操作新区域。 */
    uint64 NextId = 0;
    /** 所有已经登记的固定区域。 */
    TMap<uint64, FArea> Areas;
    /** 每个中心只进入一个格，常规半径不会超过一个格宽。 */
    TMap<FIntPoint, TSet<uint64>> Cells;
    /** 特大区域数量少，单独检查，避免占用大量网格。 */
    TSet<uint64> LargeAreas;
    /** 未休眠区域必须参与离开判定，包括玩家传送以及掉线。 */
    TSet<uint64> Active;
};
