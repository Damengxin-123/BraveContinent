#include "LxRoadLampsComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

ULxRoadLampsComponent::ULxRoadLampsComponent()
{
 SingleMesh=TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/CoastalRoad/路灯/车行晶灯.车行晶灯")));
 DualMesh=TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/CoastalRoad/路灯/双头晶灯.双头晶灯")));
 SetMobility(EComponentMobility::Movable);
 SetCollisionProfileName(TEXT("BlockAll"));
 // UE 会用禁止继承编辑的蓝图模板覆盖 ISM 点位；每条路必须保留自己的实例布局。
 bEditableWhenInherited=true;
}

FLxRoadLampClockRequested& ULxRoadLampsComponent::OnClockRequested()
{
 static FLxRoadLampClockRequested Event;
 return Event;
}

void ULxRoadLampsComponent::RequestClock()
{
 if(bClockRequested || !HasBegunPlay() || GetInstanceCount()==0) return;
 bClockRequested=true;
 OnClockRequested().Broadcast(this);
}

void ULxRoadLampsComponent::BeginPlay()
{
 Super::BeginPlay();
 SyncLights();
 RequestClock();
}

void ULxRoadLampsComponent::SetBrightness(float Alpha)
{
 Brightness=FMath::Clamp(Alpha,0.f,1.f);
 SetCustomPrimitiveDataFloat(0,1.f-Brightness);
 const bool bDual=GetStaticMesh() && GetStaticMesh()==DualMesh.Get();
 for(int32 I=0;I<Lights.Num();++I)
  if(IsValid(Lights[I])) Lights[I]->SetIntensity(Brightness*(bDual && (I%2) ? 1265.f : 2800.f));
}

void ULxRoadLampsComponent::OnRegister()
{
 Super::OnRegister();
 if(!IsTemplate()) SyncLights();
}

void ULxRoadLampsComponent::OnUnregister()
{
 for(auto& Light:Lights) if(IsValid(Light)) Light->DestroyComponent();
 Lights.Reset();
 Super::OnUnregister();
}

void ULxRoadLampsComponent::SyncLights()
{
 if(!IsRegistered() || !GetOwner() || !GetWorld()) return;
 const bool bDual=GetStaticMesh() && GetStaticMesh()==DualMesh.Get();
 const int32 Heads=bDual ? 2 : 1;
 const int32 Required=GetStaticMesh() ? GetInstanceCount()*Heads : 0;
 while(Lights.Num()>Required)
 {
  USpotLightComponent* Last=Lights.Pop();
  if(IsValid(Last)) Last->DestroyComponent();
 }
 for(int32 I=0;I<Required;++I)
 {
  const bool bWalk=bDual && (I%2);
  const bool bNew=!Lights.IsValidIndex(I) || !IsValid(Lights[I]);
  if(bNew)
  {
   auto* Light=NewObject<USpotLightComponent>(GetOwner(),NAME_None,RF_Transient|RF_DuplicateTransient|RF_TextExportTransient);
   Light->SetupAttachment(this);
   Light->SetMobility(EComponentMobility::Movable);
   Light->SetCastShadows(false);
   Light->SetIntensityUnits(ELightUnits::Lumens);
   Light->SetLightColor(FLinearColor(1.f,.79f,.47f));
   Light->SetInnerConeAngle(20.f);
   Light->SetOuterConeAngle(50.f);
   Light->MaxDrawDistance=7000.f;
   Light->MaxDistanceFadeRange=1000.f;
   if(I==Lights.Num()) Lights.Add(Light);
   else Lights[I]=Light;
  }
  auto* Light=Lights[I].Get();
  FTransform Pole;
  GetInstanceTransform(I/Heads,Pole,false);
  const FVector Position=Pole.TransformPosition(bWalk ? FVector(115.,0.,445.) : FVector(-180.,0.,625.));
  Light->SetRelativeLocation(Position);
  Light->SetWorldRotation(FRotator(-90.,0.,0.));
  Light->SetAttenuationRadius(bWalk ? 1000.f : 1500.f);
  Light->SetSourceRadius(bWalk ? 23.f : 30.f);
  Light->SetIntensity(Brightness*(bWalk ? 1265.f : 2800.f));
  if(bNew) Light->RegisterComponent();
 }
}

void ULxRoadLampsComponent::ApplyLayout(const TArray<FTransform>& Poses,ELxRoadLampKind Kind)
{
 UStaticMesh* Mesh=Poses.IsEmpty() ? nullptr : (Kind==ELxRoadLampKind::Dual ? DualMesh : SingleMesh).LoadSynchronous();
 bool bChanged=GetStaticMesh()!=Mesh;
 if(bChanged) SetStaticMesh(Mesh);
 const int32 Count=Mesh ? Poses.Num() : 0;
 while(GetInstanceCount()>Count)
 {
  RemoveInstance(GetInstanceCount()-1);
  bChanged=true;
 }
 for(int32 I=0;I<Count;++I)
 {
  FTransform Local=Poses[I].GetRelativeTransform(GetComponentTransform());
  if(I==GetInstanceCount()) { AddInstance(Local); bChanged=true; continue; }
  FTransform Old;
  GetInstanceTransform(I,Old);
  if(!Old.Equals(Local,.001))
  {
   UpdateInstanceTransform(I,Local,false,false,true);
   bChanged=true;
  }
 }
 if(bChanged) { MarkRenderStateDirty(); SyncLights(); }
 RequestClock();
}
