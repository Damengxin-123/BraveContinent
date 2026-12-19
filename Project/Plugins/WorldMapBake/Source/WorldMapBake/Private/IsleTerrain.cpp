#include "CoreMinimal.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "MeshPartition.h"
#include "MeshPartitionDefinition.h"
#include "MeshPartitionEditorComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/RuntimeHashSet/WorldPartitionRuntimeHashSet.h"
#include "WorldPartition/WorldPartition.h"

namespace IsleTerrain
{
using namespace UE::MeshPartition;
using UE::Geometry::FDynamicMesh3;
constexpr int32 Side = 128; // 每个可编辑基底最多容纳 128 × 128 个采样格。
constexpr double Units = 100.00; // 引擎厘米与清单米之间的换算。

// 两套岛屿使用相同的近岸裁切算法，分别保存规则、变体、标记与常驻远景。
struct FIslandMode
{
	const TCHAR* Key; // 同时用于输入目录、平台构建变体和日志。
	const TCHAR* Manifest; // Saved 下对应目录中的清单名。
	const TCHAR* Root; // 仅存放本模式资产的项目目录。
	const TCHAR* Surface; // 该模式的世界坐标地表材质短名。
	const TCHAR* Layer; // 用于按短名增量构建的 HLOD 层。
	const TCHAR* Pipeline; // 存放近景、碰撞和远景转换器的资产名。
	const TCHAR* Definition; // 原生 Mesh Partition 规则名。
	const TCHAR* Marker; // 世界和分区主 Actor 使用的防重标记。
	const TCHAR* BaseTag; // 编辑器基底 Actor 的分类标记。
	float Cut; // 海底裁切标高，单位为米。
	double FarEdge; // 远景聚类目标边长，单位为米。零表示保留大陆配置。
};

// 原群岛配置保留原来的 10.00 米采样及旧资产名。
static constexpr FIslandMode Islands = {TEXT("Islands"),TEXT("islands.json"),TEXT("/Game/项目内容/勇者大陆/群岛/"),
	TEXT("岛地"),TEXT("群岛远景"),TEXT("群岛构建"),TEXT("群岛地形规则"),TEXT("独立群岛"),TEXT("群岛基底"),-20.00f,0.00};
// 碎岛按 2.00 或 2.50 米采样，远景保留细碎的岬角、凹湾轮廓。
static constexpr FIslandMode Skerries = {TEXT("Skerries"),TEXT("skerries.json"),TEXT("/Game/项目内容/勇者大陆/近岸碎岛/"),
	TEXT("碎岛地"),TEXT("碎岛远景"),TEXT("碎岛构建"),TEXT("碎岛地形规则"),TEXT("独立近岸碎岛"),TEXT("近岸碎岛基底"),-12.00f,5.00};

// 每座岛的规则网格。行列方向与世界 XY 一致。
struct FIsland
{
	FString Name; // 编辑器显示的岛名。
	FString Cluster; // 碎岛清单中的群组标识，用于区分各岛所属海湾。
	double X0 = 0.00, Y0 = 0.00, Step = 0.00; // 左上角与采样间距，单位为米。
	int32 NX = 0, NY = 0; // 横纵顶点数。
	TArray<float> Z; // 按行优先存储的小端单精度高程。
};

// 全部岛屿通过尺寸、范围和高程校验后才开始写入资产。
static bool Read(UWorld* World, const FIslandMode& Mode, TArray<FIsland>& Items)
{
	const FString Dir = FPaths::ProjectSavedDir() / Mode.Key;
	FString Text;
	TSharedPtr<FJsonObject> Doc;
	if (!FFileHelper::LoadFileToString(Text, *(Dir / Mode.Manifest))
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc) || !Doc) return false;
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (!Doc->TryGetArrayField(TEXT("items"), Rows) || !Rows || Rows->IsEmpty()) return false;
	TSet<FString> Names;
	for (const auto& Value : *Rows)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value || !Value->TryGetObject(Object) || !Object || !(*Object)) return false;
		const FJsonObject& Row = **Object;
		FIsland& Isle = Items.Emplace_GetRef();
		FString File;
		if (!Row.TryGetStringField(TEXT("name"), Isle.Name) || !Row.TryGetStringField(TEXT("file"), File)
			|| !Row.TryGetNumberField(TEXT("x0"), Isle.X0) || !Row.TryGetNumberField(TEXT("y0"), Isle.Y0)
			|| !Row.TryGetNumberField(TEXT("step"), Isle.Step) || !Row.TryGetNumberField(TEXT("nx"), Isle.NX)
			|| !Row.TryGetNumberField(TEXT("ny"), Isle.NY)) return false;
		const bool bSkerry = Mode.FarEdge > 0.00;
		if (bSkerry && !Row.TryGetStringField(TEXT("cluster"), Isle.Cluster))
		{
			int32 ClusterNumber;
			if (!Row.TryGetNumberField(TEXT("cluster"), ClusterNumber)) return false;
			Isle.Cluster = FString::FromInt(ClusterNumber);
		}
		if (Isle.Name.IsEmpty() || (bSkerry && Isle.Cluster.IsEmpty())) return false;
		if (bSkerry) Isle.Name = Isle.Cluster + TEXT("·") + Isle.Name;
		const bool bValidStep = bSkerry ? (FMath::IsNearlyEqual(Isle.Step, 2.00) || FMath::IsNearlyEqual(Isle.Step, 2.50)) : FMath::IsNearlyEqual(Isle.Step, 10.00);
		if (Names.Contains(Isle.Name) || File.IsEmpty() || File != FPaths::GetCleanFilename(File)
			|| !FMath::IsFinite(Isle.X0) || !FMath::IsFinite(Isle.Y0) || !bValidStep
			|| Isle.NX < 2 || Isle.NY < 2 || int64(Isle.NX)*Isle.NY > 16000000) return false;
		Names.Add(Isle.Name);
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *(Dir / File)) || Bytes.Num() != int64(Isle.NX)*Isle.NY*sizeof(float)) return false;
		Isle.Z.SetNumUninitialized(Isle.NX*Isle.NY);
		FMemory::Memcpy(Isle.Z.GetData(), Bytes.GetData(), Bytes.Num());
		bool bLand = false;
		for (int32 J = 0; J < Isle.NY; ++J)
			for (int32 I = 0; I < Isle.NX; ++I)
			{
				const float Z = Isle.Z[J*Isle.NX+I];
				if (!FMath::IsFinite(Z) || ((J==0 || I==0 || J+1==Isle.NY || I+1==Isle.NX) && Z >= Mode.Cut))
				{
					UE_LOG(LogTemp, Error, TEXT("%s 网格含无效高度或海底范围未闭合 %s (%d,%d)"), Mode.Key, *Isle.Name, I, J);
					return false;
				}
				bLand |= Z > 0.00f;
			}
		if (!bLand) return false;
	}
	// 分区主 Actor 总是载入；也检测上次保存中断时留下的半成品，避免重复落岛。
	for (TActorIterator<AMeshPartition> It(World); It; ++It)
		if (It->ActorHasTag(FName(Mode.Marker)) || Names.Contains(It->GetActorLabel()))
		{
			UE_LOG(LogTemp, Error, TEXT("%s 已有同名或已创建的岛屿分区：%s。"), Mode.Key, *It->GetActorLabel());
			return false;
		}
	return true;
}

// 仅保存本次显式指定的包。世界分区 Actor 必须以外部包方式保存。
static bool Save(UPackage* Package, UObject* Asset = nullptr)
{
	const bool Map = Asset && Asset->IsA<UWorld>();
	const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(),
		Map ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = Asset ? (RF_Public | RF_Standalone) : RF_Standalone;
	if (UPackage::SavePackage(Package, Asset, *File, Args)) return true;
	UE_LOG(LogTemp, Error, TEXT("Islands 保存失败 %s"), *File);
	return false;
}

// 从原资产复制配置。保留已有目标供上次中止后重试，不写回源资产。
template<class T>
static T* Copy(T* Source, const TCHAR* Root, const TCHAR* Name, bool& bNew)
{
	const FString Path = FString(Root) + Name;
	bNew = !FPackageName::DoesPackageExist(Path);
	if (!bNew) return LoadObject<T>(nullptr, *(Path + TEXT(".") + Name));
	auto* Asset = DuplicateObject<T>(Source, CreatePackage(*Path), FName(Name));
	if (Asset)
	{
		Asset->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Asset);
	}
	return Asset;
}

// 群岛使用独立构建变体及 HLOD 层，使离岸岛和大陆海底不会被合并为同一个 HLOD。
static UMeshPartitionDefinition* Rules(UWorld* World, UMaterialInterface* Surface, const FIslandMode& Mode)
{
	auto* Source = LoadObject<UMeshPartitionDefinition>(nullptr, TEXT("/Game/项目内容/勇者大陆/大世界/地形规则.地形规则"));
	auto* SourceLayer = LoadObject<UHLODLayer>(nullptr, TEXT("/Game/项目内容/勇者大陆/大世界/地形远景.地形远景"));
	if (!Source || !SourceLayer || Source->GetCompiledSectionBuildVariants().Num() != 1) return nullptr;
	auto* SourcePipe = Source->GetCompiledSectionBuildVariants()[0].TransformerPipeline.Get();
	if (!SourcePipe) return nullptr;
	bool bNew = false;
	auto* Layer = Copy(SourceLayer, Mode.Root, Mode.Layer, bNew);
	if (!Layer || (bNew && !Save(Layer->GetPackage(), Layer))) return nullptr;
	auto* Pipeline = Copy(SourcePipe, Mode.Root, Mode.Pipeline, bNew);
	if (!Pipeline) return nullptr;
	bool bHasLayer = false;
	bool bFarEdgeValidated = Mode.FarEdge == 0.00;
	auto* TransformerArray = FindFProperty<FArrayProperty>(Pipeline->GetClass(), TEXT("Transformers"));
	if (!TransformerArray) return nullptr;
	for (auto& Entry : *TransformerArray->ContainerPtrToValuePtr<TArray<TInstancedStruct<FTransformer>>>(Pipeline))
	{
		if (!Entry.IsValid()) continue;
		if (Mode.FarEdge > 0.00 && Entry.GetScriptStruct()->GetFName() == FName(TEXT("FarFieldTransformer")))
		{
			auto* Field = FindFProperty<FFloatProperty>(Entry.GetScriptStruct(), TEXT("FarFieldMeshEdgeLength"));
			if (!Field) return nullptr;
			const float Length = float(Mode.FarEdge * Units);
			if (bNew) Field->SetPropertyValue_InContainer(Entry.GetMutableMemory(), Length);
			bFarEdgeValidated = FMath::IsNearlyEqual(Field->GetPropertyValue_InContainer(Entry.GetMutableMemory()), Length);
		}
		if (Entry.GetScriptStruct()->GetFName() != FName(TEXT("WPActorPropertiesTransformer"))) continue;
		if (auto* Field = FindFProperty<FSoftObjectProperty>(Entry.GetScriptStruct(), TEXT("HLODLayer")))
		{
			auto* Ref = Field->ContainerPtrToValuePtr<TSoftObjectPtr<UHLODLayer>>(Entry.GetMutableMemory());
			if (bNew) *Ref = Layer;
			bHasLayer = Ref->ToSoftObjectPath() == FSoftObjectPath(Layer);
		}
	}
	if (!bHasLayer || !bFarEdgeValidated || (bNew && !Save(Pipeline->GetPackage(), Pipeline))) return nullptr;
	auto* Def = Copy(Source, Mode.Root, Mode.Definition, bNew);
	if (!Def) return nullptr;
	const FName Variant(Mode.Key);
	if (bNew)
	{
		auto* Mat = FindFProperty<FObjectProperty>(Def->GetClass(), TEXT("Material"));
		auto* Builds = FindFProperty<FArrayProperty>(Def->GetClass(), TEXT("CompiledSectionBuildVariants"));
		auto* Runtime = FindFProperty<FStructProperty>(Def->GetClass(), TEXT("PerPlatformRuntimeSettings"));
		if (!Mat || !Builds || !Runtime) return nullptr;
		Mat->SetObjectPropertyValue_InContainer(Def, Surface);
		auto& Variants = *Builds->ContainerPtrToValuePtr<TArray<FCompiledSectionBuildVariant>>(Def);
		if (Variants.Num() != 1) return nullptr;
		Variants[0].Name = Variant;
		Variants[0].TransformerPipeline = Pipeline;
		auto& Settings = *Runtime->ContainerPtrToValuePtr<FPerPlatformRuntimeSettings>(Def);
		Settings.Default.BuildVariantNames = {Variant};
		Settings.PerPlatform.Reset();
		if (!Save(Def->GetPackage(), Def)) return nullptr;
	}
	auto Variants = Def->GetCompiledSectionBuildVariants();
	if (Def->GetMaterial() != Surface || Variants.Num()!=1 || Variants[0].Name != Variant || Variants[0].TransformerPipeline != Pipeline) return nullptr;
	// 只追加一项常驻远景层，不改变默认流送网格、加载距离和现有远景绑定。
	auto* Hash = Cast<UWorldPartitionRuntimeHashSet>(World->GetWorldPartition()->RuntimeHash);
	if (!Hash) return nullptr;
	const FName Grid = Hash->GetDefaultGrid();
	auto Layers = Hash->GetHLODSetupLayers(Grid, NAME_None);
	if (!Layers.Contains(SourceLayer)) return nullptr;
	if (!Layers.Contains(Layer))
	{
		Layers.Add(Layer);
		if (!Hash->SetHLODSetupLayers(Grid, NAME_None, Layers)) return nullptr;
	}
	return Hash->IsValidHLODLayer(Grid, FSoftObjectPath(Layer)) ? Def : nullptr;
}

// 每一对全局端点采用唯一的边键，包含等高线与网格的交点。同一边从两侧访问时计算相同。
static bool Tile(const FIsland& Isle, float Cut, int32 Left, int32 Top, int32 Right, int32 Bottom, FVector& Center, FDynamicMesh3& Mesh)
{
	const double MidX = 0.50*(Left+Right), MidY = 0.50*(Top+Bottom);
	Center = FVector(Isle.X0 + MidX*Isle.Step, Isle.Y0 + MidY*Isle.Step, 0.00) * Units;
	Mesh.EnableAttributes();
	auto* Normals = Mesh.Attributes()->PrimaryNormals();
	auto* UVs = Mesh.Attributes()->PrimaryUV();
	TMap<uint64,int32> Vertices;
	// 通过全岛的高度梯度求法线，外缘使用单边差分。
	auto Gradient = [&Isle](int32 I, int32 J)
	{
		const int32 L=FMath::Max(0,I-1), R=FMath::Min(Isle.NX-1,I+1), T=FMath::Max(0,J-1), B=FMath::Min(Isle.NY-1,J+1);
		return FVector2D((Isle.Z[J*Isle.NX+R]-Isle.Z[J*Isle.NX+L])/((R-L)*Isle.Step),
			(Isle.Z[B*Isle.NX+I]-Isle.Z[T*Isle.NX+I])/((B-T)*Isle.Step));
	};
	// 原顶点使用相同端点编号，跨过裁切面的边只创建一个交点。
	auto Vertex = [&](int32 A, int32 B)
	{
		if (Isle.Z[A] == Cut) B = A;
		else if (Isle.Z[B] == Cut) A = B;
		if (A>B) Swap(A,B);
		const uint64 Key = (uint64(uint32(A))<<32) | uint32(B);
		if (const int32* V = Vertices.Find(Key)) return *V;
		const double T = A==B ? 0.00 : (double(Cut)-Isle.Z[A])/(double(Isle.Z[B])-Isle.Z[A]);
		const int32 AX=A%Isle.NX, AY=A/Isle.NX, BX=B%Isle.NX, BY=B/Isle.NX;
		const double X=AX+(BX-AX)*T, Y=AY+(BY-AY)*T, Z=A==B ? Isle.Z[A] : Cut;
		const FVector2D GA=Gradient(AX,AY), G=A==B ? GA : GA+(Gradient(BX,BY)-GA)*T;
		const int32 V=Mesh.AppendVertex(FVector((X-MidX)*Isle.Step,(Y-MidY)*Isle.Step,Z)*Units);
		Normals->AppendElement(FVector3f(FVector(-G.X,-G.Y,1.00).GetSafeNormal()));
		UVs->AppendElement(FVector2f(float(X/(Isle.NX-1)),float(Y/(Isle.NY-1))));
		Vertices.Add(Key,V);
		return V;
	};
	// 按既有左上至右下对角线剖分，再用海底标高裁成三角形或四边形。
	auto Face = [&](int32 A, int32 B, int32 C)
	{
		if (Isle.Z[A]<=Cut && Isle.Z[B]<=Cut && Isle.Z[C]<=Cut) return true;
		const int32 Ids[]={A,B,C};
		int32 Ring[6], N=0;
		for (int32 J=0;J<3;++J)
		{
			const int32 U=Ids[J], V=Ids[(J+1)%3];
			if (Isle.Z[U]>=Cut) Ring[N++]=Vertex(U,U);
			if ((Isle.Z[U]<Cut && Isle.Z[V]>Cut) || (Isle.Z[U]>Cut && Isle.Z[V]<Cut)) Ring[N++]=Vertex(U,V);
		}
		for (int32 K=1; K+1<N; ++K)
		{
			const UE::Geometry::FIndex3i Tri(Ring[0],Ring[K],Ring[K+1]);
			const int32 ID=Mesh.AppendTriangle(Tri);
			if (ID<0) return false;
			UVs->SetTriangle(ID,Tri);
			Normals->SetTriangle(ID,Tri);
		}
		return true;
	};
	for (int32 J=Top; J<Bottom; ++J)
		for (int32 I=Left; I<Right; ++I)
		{
			const int32 A=J*Isle.NX+I, D=A+Isle.NX+1;
			if (!Face(A,D,A+1) || !Face(A,A+Isle.NX,D)) return false;
		}
	return true;
}

// 仅保存新岛的外部 Actor 包与本次新增 HLOD 绑定所在的关卡。正式区块由官方命令行增量编译。
static void Build(const FIslandMode& Mode)
{
	UWorld* W=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!W || !W->GetWorldPartition() || W->GetPackage()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图")
		|| !W->GetWorldSettings()->ActorHasTag(TEXT("大陆宽版"))) return;
	// 统一大陆关卡不再使用独立岛屿或旧高度图生成地表。
	if (W->GetWorldSettings()->ActorHasTag(TEXT("群岛已并入大陆"))) return;
	auto Fail=[&Mode](const TCHAR* Stage) { UE_LOG(LogTemp,Error,TEXT("%s 未完成：%s。"),Mode.Key,Stage); };
	if (W->GetWorldSettings()->ActorHasTag(FName(Mode.Marker))) { UE_LOG(LogTemp,Display,TEXT("%s already built; skipped"),Mode.Key); return; }
	TArray<FIsland> Items;
	if (!Read(W, Mode, Items)) { Fail(TEXT("岛屿清单校验")); return; }
	const FString SurfacePath = FString(Mode.Root) + Mode.Surface + TEXT(".") + Mode.Surface;
	auto* Surface=LoadObject<UMaterialInterface>(nullptr, *SurfacePath);
	if (!Surface) { Fail(TEXT("缺少岛地材质")); return; }
	auto* Def=Rules(W,Surface,Mode);
	if (!Def) { Fail(TEXT("群岛构建规则或远景绑定")); return; }
	int32 Count=0;
	TArray<UPackage*> Packages;
	for (const FIsland& Isle:Items)
	{
		auto* Island=W->SpawnActor<AMeshPartition>(AMeshPartition::StaticClass(),FTransform::Identity);
		if (!Island || Island->GetPackage()==W->GetPackage()) { Fail(TEXT("独立地形 Actor 外部包")); return; }
		Island->SetActorLabel(Isle.Name);
		Island->Tags.Add(FName(Mode.Marker));
		if (!Isle.Cluster.IsEmpty()) Island->Tags.Add(FName(*(TEXT("岛群_") + Isle.Cluster)));
		Island->SetMeshPartitionDefinition(Def);
		auto* Editor=NewObject<UMeshPartitionEditorComponent>(Island,TEXT("MegaMeshEditorComponent"),RF_Transactional);
		Island->SetMeshPartitionComponent(Editor);
		Packages.Add(Island->GetPackage());
		int32 Num=0;
		for (int32 J=0;J<Isle.NY-1;J+=Side)
			for (int32 I=0;I<Isle.NX-1;I+=Side)
			{
				FVector Center;
				FDynamicMesh3 Mesh;
				if (!Tile(Isle,Mode.Cut,I,J,FMath::Min(I+Side,Isle.NX-1),FMath::Min(J+Side,Isle.NY-1),Center,Mesh)) { Fail(TEXT("构建等深线三角形")); return; }
				if (!Mesh.TriangleCount()) continue;
				auto* Base=Editor->SpawnBaseModifier(MoveTemp(Mesh),{Surface},FTransform(Center));
				if (!Base || Base->GetPackage()==W->GetPackage()) { Fail(TEXT("岛屿基底 Actor 外部包")); return; }
				Base->SetActorLabel(FString::Printf(TEXT("%s_%02d_%02d"),*Isle.Name,1+I/Side,1+J/Side));
				Base->Tags.Add(FName(Mode.BaseTag));
				Base->MarkPackageDirty();
				Packages.Add(Base->GetPackage());
				++Num;
			}
		Island->MarkPackageDirty();
		Count+=Num;
		UE_LOG(LogTemp,Display,TEXT("%s %s : %d editable bases"),Mode.Key,*Isle.Name,Num);
	}
	for (UPackage* P:Packages) if (!Save(P)) return;
	auto* WS=W->GetWorldSettings();
	WS->Tags.AddUnique(FName(Mode.Marker));
	WS->MarkPackageDirty();
	if (WS->GetPackage()!=W->GetPackage() && !Save(WS->GetPackage())) return;
	W->MarkPackageDirty();
	if (Save(W->GetPackage(),W)) UE_LOG(LogTemp,Display,TEXT("%s OK %d partitions, %d bases"),Mode.Key,Items.Num(),Count);
}

// 仅在宽版勇者大陆创建岛屿；已创建时不会重复叠加。
static FAutoConsoleCommand Command(TEXT("Continent.Islands"),TEXT("创建独立群岛地形"),FConsoleCommandDelegate::CreateLambda([] { Build(Islands); }));
// 单独创建近岸碎岛，不读取旧群岛清单，也不改写旧岛的变体或远景网格。
static FAutoConsoleCommand SkerriesCommand(TEXT("Continent.Skerries"),TEXT("创建近岸碎岛地形"),FConsoleCommandDelegate::CreateLambda([] { Build(Skerries); }));
}
