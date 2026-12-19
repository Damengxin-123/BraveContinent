#include "BCGrassFootprints.h"
#include "BCGrassFootprintToken.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"

namespace
{
	/** 米到虚幻世界坐标的换算。 */
	constexpr double Units = 100.00;
	/** 识别项目中承担建筑占地、屋盖或硬质铺装的网格。 */
	bool IsStructure(const FString& Name)
	{
		for (const TCHAR* Part : {TEXT("民居"), TEXT("村舍"), TEXT("工坊"), TEXT("商会"), TEXT("公会"), TEXT("市政厅"),
			TEXT("图书馆"), TEXT("储物棚"), TEXT("木棚"), TEXT("雨棚"), TEXT("休息棚"), TEXT("草棚"), TEXT("茶亭"),
			TEXT("灯塔"), TEXT("哨塔"), TEXT("地坪"), TEXT("石坪"), TEXT("楼板"), TEXT("屋板"), TEXT("坡瓦"),
			TEXT("屋顶"), TEXT("地板"), TEXT("门阶"), TEXT("桥面"), TEXT("铺砖"), TEXT("石板路"),
			TEXT("Building"), TEXT("_House"), TEXT("_Roof"), TEXT("_Floor")})
			if (Name.Contains(Part)) return true;
		return false;
	}
}

FBCGrassFootprints::~FBCGrassFootprints()
{
	for (const auto& Pair : Active) ALandscapeProxy::RemoveExclusionBox(Pair.Value.Get());
}

bool FBCGrassFootprints::Contains(const FVector& Position) const
{
	const int32 Y=FMath::FloorToInt32(Position.Y/Units);
	for (const auto& Pair : Active)
	{
		const auto& S=Pair.Key;
		if (S.Y<=Y && Y<S.Y1 && Position.X>=S.X0*Units && Position.X<S.X1*Units && Position.Z<=S.Top*Units)
			return true;
	}
	return false;
}

bool FBCGrassFootprints::Update(UWorld& World,const FVector& View)
{
	const double Now=FPlatformTime::Seconds();
	if (Now<NextCheck) return false;
	NextCheck=Now+1.00;
	const FBox Near(View-FVector(125.00,125.00,160.00)*Units,View+FVector(125.00,125.00,160.00)*Units);
	TSet<FStrip> Wanted;
	// 逐行裁剪旋转后的包围盒，让斜放的房屋仍保留墙角外的草。
	auto AddBounds=[&](const FBox& Local,const FTransform& Transform)
	{
		const FBox Bounds=Local.TransformBy(Transform);
		if (!Near.Intersect(Bounds)) return;
		FVector P[8];
		for (int I=0; I<8; ++I)
			P[I]=Transform.TransformPosition(FVector(I&1?Local.Max.X:Local.Min.X,
				I&2?Local.Max.Y:Local.Min.Y,I&4?Local.Max.Z:Local.Min.Z))/Units;
		const int32 Top=FMath::CeilToInt32(Bounds.Max.Z/Units+0.50);
		const int32 Start=FMath::FloorToInt32(FMath::Max(Bounds.Min.Y,Near.Min.Y)/Units);
		const int32 End=FMath::CeilToInt32(FMath::Min(Bounds.Max.Y,Near.Max.Y)/Units);
		for (int32 Y=Start; Y<End; ++Y)
		{
			double Left=MAX_dbl,Right=-MAX_dbl;
			auto Extend=[&](double X){ Left=FMath::Min(Left,X); Right=FMath::Max(Right,X); };
			for (int I=0; I<8; ++I)
			{
				if (P[I].Y>=Y && P[I].Y<=Y+1) Extend(P[I].X);
				for (const int Bit : {1,2,4})
				{
					if (I&Bit) continue;
					const FVector& B=P[I|Bit];
					if (FMath::IsNearlyEqual(B.Y,P[I].Y)) continue;
					for (const double Cut : {double(Y),double(Y+1)})
					{
						const double T=(Cut-P[I].Y)/(B.Y-P[I].Y);
						if (T>=0 && T<=1) Extend(FMath::Lerp(P[I].X,B.X,T));
					}
				}
			}
			if (Left<=Right) Wanted.Add({FMath::FloorToInt32(Left),FMath::CeilToInt32(Right+0.01),Y,Top,Y+1});
		}
	};
	static const FName Exclude(TEXT("地形草禁种"));
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		const bool bTagged=It->ActorHasTag(Exclude) || IsStructure(It->GetClass()->GetName());
		for (UActorComponent* Part : It->GetComponents())
		{
			auto* C=Cast<UStaticMeshComponent>(Part);
			if (!C || !C->IsRegistered() || !C->IsVisible() || !Near.Intersect(C->Bounds.GetBox())) continue;
			UStaticMesh* Mesh=C->GetStaticMesh();
			if (!Mesh) continue;
			if (!bTagged && !C->ComponentHasTag(Exclude))
			{
				bool* Known=MeshKinds.Find(Mesh);
				if (!Known) Known=&MeshKinds.Add(Mesh,IsStructure(Mesh->GetName()));
				if (!*Known) continue;
			}
			const FBox Local=Mesh->GetBoundingBox();
			if (auto* Instances=Cast<UInstancedStaticMeshComponent>(C))
			{
				for (int32 I : Instances->GetInstancesOverlappingBox(Near,true))
				{
					FTransform T;
					if (Instances->GetInstanceTransform(I,T,true)) AddBounds(Local,T);
				}
			}
			else AddBounds(Local,C->GetComponentTransform());
		}
	}
	// 相同宽度与高度的连续行合为一个原生排除盒。
	TSet<FStrip> Merged;
	for (const FStrip& S : Wanted)
	{
		FStrip Prev=S;
		--Prev.Y;
		--Prev.Y1;
		if (Wanted.Contains(Prev)) continue;
		FStrip Next=S, Box=S;
		++Next.Y;
		++Next.Y1;
		while (Wanted.Contains(Next))
		{
			Box.Y1=Next.Y1;
			++Next.Y;
			++Next.Y1;
		}
		Merged.Add(Box);
	}
	Wanted=MoveTemp(Merged);
	bool Changed=false;
	for (auto It=Active.CreateIterator(); It; ++It)
	{
		if (!Wanted.Contains(It.Key()))
		{
			ALandscapeProxy::RemoveExclusionBox(It.Value().Get());
			It.RemoveCurrent();
			Changed=true;
		}
	}
	for (const FStrip& S : Wanted)
	{
		if (Active.Contains(S)) continue;
		UObject* Owner=NewObject<UBCGrassFootprintToken>(GetTransientPackage(),NAME_None,RF_Transient);
		Active.Add(S,TStrongObjectPtr<UObject>(Owner));
		ALandscapeProxy::AddExclusionBox(Owner,FBox(FVector(S.X0*Units,S.Y*Units,-WORLD_MAX),
			FVector(S.X1*Units,S.Y1*Units,S.Top*Units)));
		Changed=true;
	}
	return Changed;
}
