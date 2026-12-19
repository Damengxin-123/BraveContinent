#include "LxHotspotGrid.h"

namespace LxHotspots
{
    /** 网格边长及进入、退出最远一档的距离，单位米。 */
    constexpr double CellMeters = 100.00;
    constexpr double SleepMeters = 500.00;
    constexpr double ExitMeters = 550.00;
    /** 连续远离后再降频，单位秒。 */
    constexpr double GraceSeconds = 3.00;

    /** 使用向下取整兼容原点以西、以南的负坐标。 */
    FIntPoint Cell(const FVector& Position)
    {
        return FIntPoint(FMath::FloorToInt(Position.X / (100.00 * CellMeters)),
                         FMath::FloorToInt(Position.Y / (100.00 * CellMeters)));
    }
}

uint64 FLxHotspotGrid::Watch(UObject* Owner, FVector Center, double RadiusMeters, FLxHeatChanged Changed)
{
    if (!IsValid(Owner) || Center.ContainsNaN() || !FMath::IsFinite(RadiusMeters) ||
        RadiusMeters < 0.00 || !Changed.IsBound()) return 0;
    const uint64 Id = ++NextId;
    Areas.Add(Id, FArea{Owner, Center, RadiusMeters, MoveTemp(Changed)});
    if (RadiusMeters > LxHotspots::CellMeters) LargeAreas.Add(Id);
    else Cells.FindOrAdd(LxHotspots::Cell(Center)).Add(Id);
    Active.Add(Id);
    return Id;
}

void FLxHotspotGrid::Forget(uint64 Id)
{
    const FArea* Area = Areas.Find(Id);
    if (!Area) return;
    const FIntPoint Key = LxHotspots::Cell(Area->Center);
    if (auto* Bucket = Cells.Find(Key))
    {
        Bucket->Remove(Id);
        if (Bucket->IsEmpty()) Cells.Remove(Key);
    }
    LargeAreas.Remove(Id);
    Active.Remove(Id);
    Areas.Remove(Id);
}

void FLxHotspotGrid::Prune()
{
    TArray<uint64> Removed;
    for (const auto& Pair : Areas)
        if (!Pair.Value.Owner.IsValid() || !Pair.Value.Changed.IsBound()) Removed.Add(Pair.Key);
    for (uint64 Id : Removed) Forget(Id);
}

ELxHeat FLxHotspotGrid::Classify(double DistanceMeters, ELxHeat Previous)
{
    if (DistanceMeters <= (Previous == ELxHeat::Near ? 65.00 : 50.00)) return ELxHeat::Near;
    if (DistanceMeters <= (Previous <= ELxHeat::Normal ? 180.00 : 150.00)) return ELxHeat::Normal;
    if (DistanceMeters <= (Previous <= ELxHeat::Far ? LxHotspots::ExitMeters : LxHotspots::SleepMeters))
        return ELxHeat::Far;
    return ELxHeat::Sleeping;
}

void FLxHotspotGrid::Refresh(TConstArrayView<FVector> Sources, double Now)
{
    if (Areas.IsEmpty()) return;
    TSet<uint64> Candidates = Active;
    Candidates.Append(LargeAreas);
    // 已活跃区域单独跟踪；休眠区域只需要查询唤醒半径内的中心。
    const int32 Reach = FMath::CeilToInt(LxHotspots::SleepMeters / LxHotspots::CellMeters) + 1;
    for (const FVector& Source : Sources)
    {
        const FIntPoint Origin = LxHotspots::Cell(Source);
        for (int32 X = -Reach; X <= Reach; ++X)
            for (int32 Y = -Reach; Y <= Reach; ++Y)
                if (const auto* Bucket = Cells.Find(Origin + FIntPoint(X,Y))) Candidates.Append(*Bucket);
    }
    for (uint64 Id : Candidates)
    {
        FArea* Area = Areas.Find(Id);
        if (!Area) continue;
        if (!Area->Owner.IsValid() || !Area->Changed.IsBound()) { Forget(Id); continue; }
        double Nearest = TNumericLimits<double>::Max();
        for (const FVector& Source : Sources)
            Nearest = FMath::Min(Nearest, FVector::DistSquared2D(Source, Area->Center));
        const ELxHeat Next = Classify(FMath::Sqrt(Nearest) / 100.00 - Area->Radius, Area->Heat);
        if (Next > Area->Heat)
        {
            if (Area->OutsideSince < 0.00) Area->OutsideSince = Now;
            if (Now - Area->OutsideSince < LxHotspots::GraceSeconds) continue;
        }
        Area->OutsideSince = -1.00;
        if (Next == Area->Heat) continue;
        Area->Heat = Next;
        if (Next == ELxHeat::Sleeping) Active.Remove(Id);
        else Active.Add(Id);
        // 通知中允许销毁营地或重新注册，不能继续使用原来的区域地址。
        FLxHeatChanged Notify = Area->Changed;
        Notify.ExecuteIfBound(Next);
    }
}
