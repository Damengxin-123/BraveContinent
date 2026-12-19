#include "MixedForest.h"
#include "MeadowScatter.h"
#include "Engine/StaticMesh.h"

AMixedForest::AMixedForest()
{
    for(int32 I=0;I<2;++I)
    {
        auto& T=Species.AddDefaulted_GetRef();
        T.Id=FGuid(16493,0,0,I+1);
        T.Name=I==0?TEXT("白桦"):TEXT("橡树");
        const FString N=I==0?TEXT("SM_BirchTree_01_Summer"):TEXT("SM_OakTree_01_Summer");
        T.Mesh=TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/ANGRY_MESH/StylizedPack_MeadowEnvironment/Meshes/Trees/Trees_Summer/")+N+TEXT(".")+N));
        T.Rate=I==0?3.f:1.f;
    }
}
void AMixedForest::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
#if WITH_EDITOR
    if(!IsTemplate()) SyncSpeciesRows();
#endif
}
#if WITH_EDITOR
void AMixedForest::PostLoad()
{
    Super::PostLoad();
    if(!IsTemplate()) SyncSpeciesRows();
}
void AMixedForest::SyncSpeciesRows()
{
    TArray<FMixedTreeRow> Updated;
    for(const auto& T:GetClass()->GetDefaultObject<AMixedForest>()->Species)
    {
        auto& Row=Updated.AddDefaulted_GetRef();
        if(const auto* Old=Rows.FindByPredicate([&](const auto& V){return V.Id==T.Id;})) Row=*Old;
        else {Row.Enabled=true;Row.Rate=1.0f;}
        Row.Id=T.Id;Row.Name=T.Name;
    }
    Rows=MoveTemp(Updated);
}
void AMixedForest::PostEditChangeChainProperty(FPropertyChangedChainEvent& Event)
{
    if(Event.GetPropertyName()==GET_MEMBER_NAME_CHECKED(AMixedForest,Species) && Event.ChangeType==EPropertyChangeType::Duplicate)
    {
        int32 Index=Event.GetArrayIndex(TEXT("Species"));
        if(Species.IsValidIndex(Index)) Species[Index].Id=FGuid::NewGuid();
    }
    if(IsTemplate())
    {
    TSet<FGuid> Seen;
    for(auto& T:Species){if(!T.Id.IsValid()||Seen.Contains(T.Id)) T.Id=FGuid::NewGuid(); Seen.Add(T.Id);}
    }
    Super::PostEditChangeChainProperty(Event);
}
void AMixedForest::BuildLayout(FMeadowScatter& S) const
{
    // 类默认值是唯一树种目录，忽略旧关卡可能序列化的模型列表副本。
    TArray<const FMixedTreeSpecies*> Sorted;
    for(const auto& T:GetClass()->GetDefaultObject<AMixedForest>()->Species)
        if(!T.Mesh.IsNull()) Sorted.Add(&T);
    Sorted.Sort([](const auto& A,const auto& B){return A.Id<B.Id;});
    TArray<const FMixedTreeSpecies*> Active;
    TArray<double> Ends;
    double Weight=0.;
    for(const auto* T:Sorted)
    {
        const auto* Row=Rows.FindByPredicate([&](const auto& V){return V.Id==T->Id;});
        const double Share=Row?Row->Rate:1.;
        if((Row && !Row->Enabled) || !FMath::IsFinite(Share) || Share<=0.) continue;
        Active.Add(T); Weight+=Share; Ends.Add(Weight);
    }
    const int32 NX=FMath::FloorToInt(2*S.RX/3.), NY=FMath::FloorToInt(2*S.RY/3.);
    const int32 Goal=FMath::Min(NX*NY,FMath::RoundToInt(S.Area*.04*FMath::Clamp(ForestDensity,0.f,10.f)));
    if(Active.IsEmpty() || Goal<=0) return;
    FRandomStream Types(LayoutSeed), Sites(LayoutSeed);
    TArray<int32> Slots,Cells;
    // 等距采样权重区间，使整数株数与目标比例的误差小于一株。
    const double Offset=Types.FRand();
    int32 K=0;
    for(int32 I=0;I<Goal;++I)
    {
        const double Sample=(I+Offset)*Weight/Goal;
        while(K+1<Ends.Num() && Sample>=Ends[K]) ++K;
        Slots.Add(K);
    }
    for(int32 I=Slots.Num()-1;I>0;--I) Slots.Swap(I,Types.RandRange(0,I));
    for(int32 I=0;I<NX*NY;++I) Cells.Add(I);
    for(int32 I=0;I<Cells.Num() && !Slots.IsEmpty();++I)
    {
        Cells.Swap(I,Sites.RandRange(I,Cells.Num()-1));
        const double X=(Cells[I]%NX+.5)*3.-NX*1.5+Sites.FRandRange(-.5,.5);
        const double Y=(Cells[I]/NX+.5)*3.-NY*1.5+Sites.FRandRange(-.5,.5);
        if(FMath::Square(X/S.RX)+FMath::Square(Y/S.RY)>1.) continue;
        const double Size=Sites.FRandRange(.85,1.15);
        const double Yaw=Sites.FRandRange(-180.,180.);
        if(S.Add(Active[Slots.Last()]->Mesh.ToSoftObjectPath().GetLongPackageName(),X,Y,Size,-.06,false,Yaw))
            Slots.Pop(EAllowShrinking::No);
    }
}
#endif
