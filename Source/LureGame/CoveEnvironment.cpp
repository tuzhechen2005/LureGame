#include "CoveEnvironment.h"
#include "CoveTerrain.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Components/StaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
ACoveEnvironment::ACoveEnvironment() {
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 Terrain=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Terrain"));Terrain->SetupAttachment(RootComponent);
 Terrain->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LureArt/SM_CoveTerrain.SM_CoveTerrain")));
 Terrain->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/LureArt/M_Shore.M_Shore")));
 Terrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Water=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Water"));Water->SetupAttachment(RootComponent);
 Water->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LureArt/SM_WaterGrid.SM_WaterGrid")));
 Water->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/LureArt/M_LakeWater.M_LakeWater")));
 Water->SetRelativeLocation(FVector(0,6500,0));Water->SetRelativeScale3D(FVector(70,130,1));Water->SetCastShadow(false);Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 const TCHAR* Names[]={TEXT("SM_Birch"),TEXT("SM_Grass"),TEXT("SM_Rock"),TEXT("SM_ScanRock1"),TEXT("SM_ScanRock2"),TEXT("SM_ScanRock3"),TEXT("SM_ScanRock4"),TEXT("SM_ScanRock5")};
 for(const TCHAR* Name:Names){
  auto* I=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Name);I->SetupAttachment(RootComponent);
  const FString Path=FString::Printf(TEXT("/Game/LureArt/%s.%s"),Name,Name);I->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
  I->SetCollisionEnabled(ECollisionEnabled::NoCollision);Groups.Add(I);
 }
}

void ACoveEnvironment::BeginPlay(){
 Super::BeginPlay();
 // The new landform extends west without modifying the authored level.
 auto* Land=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Fishing/Trails/SM_Watershed.SM_Watershed"));
 if(Land){
  Terrain->SetMobility(EComponentMobility::Movable);
  Terrain->SetStaticMesh(Land);
  auto* Bank=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/Field/M_FieldBank.M_FieldBank"));
  Terrain->SetMaterial(0,Bank?Bank:Land->GetMaterial(0));
 }
 // The water grid's pivot is the north-west corner, with Y extending
 // backwards. One surface keeps weather, reflections and waves continuous.
 Water->SetMobility(EComponentMobility::Movable);
 Water->SetRelativeLocation(FVector(-8350,7000,0));
 Water->SetRelativeScale3D(FVector(156,135,1));
 // These clusters already have a serialized instance order. Finish their
 // edits before frame one, so distance-field uploads never read stale
 // slots left by removed birches while the cluster tree is rebuilding.
 TArray<UHierarchicalInstancedStaticMeshComponent*,TInlineAllocator<3>> Pending;
 auto BatchUpdates=[&](UInstancedStaticMeshComponent* Group){
  auto* Hism=Cast<UHierarchicalInstancedStaticMeshComponent>(Group);
  if(Hism && Hism->bAutoRebuildTreeOnInstanceChanges){
   Hism->bAutoRebuildTreeOnInstanceChanges=false;
   Pending.Add(Hism);
  }
 };
 // Keep overhanging canopies out of the first-person camera. Only the
 // runtime instances change. The authored woodland stays intact on disk.
 for(auto* Group:Groups){
  if(!Group || !Group->GetStaticMesh() || Group->GetStaticMesh()->GetName()!=TEXT("SM_Birch"))continue;
  BatchUpdates(Group);
  for(int32 I=Group->GetInstanceCount()-1;I>=0;--I){
   FTransform Tree;Group->GetInstanceTransform(I,Tree,true);
   const FVector At=Tree.GetLocation();
   if((At.X>-1180 && At.X<400 && FMath::Abs(At.Y)<2560) || At.X<=-1150 || Cove::PathDistance(At.X,At.Y)<295.f)Group->RemoveInstance(I);
  }
 }
 // Dress the margins of the three casting lanes. Use world coordinates
 // like the fish homes, so the same cover is visible from adjacent banks.
 FRandomStream Stream(774830299);
 auto Batch=[&](const TCHAR* MeshName){
  auto* Out=NewObject<UInstancedStaticMeshComponent>(this);
  Out->SetMobility(EComponentMobility::Movable);
  Out->SetupAttachment(RootComponent);
  Out->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,MeshName));
  Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Out->RegisterComponent();
  return Out;
 };

 auto* Rock=Batch(TEXT("/Game/LureArt/SM_ScanRock3.SM_ScanRock3"));
 auto* Stone=Batch(TEXT("/Game/LureArt/SM_ScanRock5.SM_ScanRock5"));
 // The authored clusters have lake-space anchors. Keep the channels between
 // the banks open even when looking at another spot from across the cove.
 auto* Reeds=Batch(TEXT("/Game/Fishing/JourneyCover/SM_ReedBeds.SM_ReedBeds"));
 auto* Wood=Batch(TEXT("/Game/Fishing/JourneyCover/SM_BaySnag.SM_BaySnag"));
 if(Reeds->GetStaticMesh())Reeds->AddInstance(FTransform(FVector(700,-1800,0)),true);
 if(Wood->GetStaticMesh())Wood->AddInstance(FTransform(FVector(1500,-230,0)),true);
 auto Place=[&](UInstancedStaticMeshComponent* Group,FVector At,FVector Size,float Pitch=0){
  if(!Group->GetStaticMesh())return;
  const FBox Bounds=Group->GetStaticMesh()->GetBoundingBox();
  FVector Scale=Size/Bounds.GetSize().ComponentMax(FVector(1));
  const FRotator Tilt(Pitch,Stream.FRandRange(0.f,360.f),0);
  Group->AddInstance(FTransform(Tilt,At-Tilt.RotateVector(Scale*Bounds.GetCenter()),Scale),true);
 };
 // Exposed granite recedes diagonally across the point.
 for(int32 I=0;I<18;++I){
  const float T=I/17.f;
  const float H=Stream.FRandRange(48,185)*(1.f-.30f*T);
  const float X=500.f+T*2150.f+Stream.FRandRange(-64,64);
  const float Y=2415.f+T*264.f+Stream.FRandRange(-135,135);
  Place(I%2?Rock:Stone,FVector(X,Y,-H*.13f),FVector(H*1.85f,H*1.21f,H),Stream.FRandRange(-22,22));
 }
 Place(Rock,FVector(1392,-324,-9),FVector(190,125,115),14);
 Place(Stone,FVector(1280,-457,-5),FVector(152,118,80),-12);

 // Reuse the level's HISM batches. Match the actual scan instead of relying
 // on the serialized order. Birch is the expensive scan (89k triangles),
 // so only a handful of young trees supplement the existing canopy.
 auto FindGroup=[&](FName MeshName)->UInstancedStaticMeshComponent*{
  for(auto* Group:Groups){
   if(Group && Group->GetStaticMesh() && Group->GetStaticMesh()->GetFName()==MeshName)return Group;
  }
  return nullptr;
 };
 auto* Grass=FindGroup(TEXT("SM_Grass"));
 auto* Birch=FindGroup(TEXT("SM_Birch"));
 auto* Granite=FindGroup(TEXT("SM_ScanRock2"));
 BatchUpdates(Grass);BatchUpdates(Granite);
 TArray<FTransform> Tufts,Saplings,Boulders;
 Tufts.Reserve(320);Saplings.Reserve(8);Boulders.Reserve(70);
 auto Range=[&](float Low,float High){return float(Stream.FRandRange(Low,High));};
 auto Ground=[&](float X,float Y,float Sink){
  return FVector(X,Y,Cove::Height(X,Y)-Sink);
 };
 auto ScatterGrass=[&](float X,float Y,float Width,float H){
  // Broad tufts need to follow the steep slope on the opposite bank.
  const FVector Up=FVector(Cove::Height(X-45,Y)-Cove::Height(X+45,Y),
   Cove::Height(X,Y-45)-Cove::Height(X,Y+45),90).GetSafeNormal();
  const FQuat Spin=FQuat::FindBetweenNormals(FVector::UpVector,Up)*FQuat(FVector::UpVector,Range(0,2*PI));
  Tufts.Emplace(Spin,Ground(X,Y,H*.09f),FVector(Width/98.f,Width/100.f,H/43.5f));
 };
 auto Outcrop=[&](float X,float Y,float H){
  // Scan 2 is 200 x 197 x 104 cm, with its origin 40 cm above the base.
  const float Pitch=Range(-16,16),Yaw=Range(-180,180);
  Boulders.Emplace(FRotator(Pitch,Yaw,0),Ground(X,Y,.10f*H),
   FVector(H*Range(1.7f,2.6f)/200.f,H/136.f,H/104.f));
 };

 // Irregular pockets along the far contour, leaving open shoreline between
 // the wooded spurs. Only the far side uses the mirrored ellipse.
 const float Spines[]={-4910,-4300,-3380,-2950,-2220,-1650,-1380,-450,
  -110,780,1120,2130,2620,3310,4160,4630};
 for(int32 I=0;I<UE_ARRAY_COUNT(Spines);++I){
  const float Y=Spines[I];
  const float Rise=Range(72,350);
  if(I%2==0){
   const float X=7000.f-Cove::ShoreX(Y)+Rise;
   const float S=Range(.31f,.55f);
   Saplings.Emplace(FRotator(0,Range(0,360),0),Ground(X,Y,140.f*S),FVector(S*1.13f,S,S*.85f));
  }
  for(int32 J=0;J<8;++J){
   const float AtY=Y+Range(-265,265);
   const float X=7000.f-Cove::ShoreX(AtY)+FMath::Max(40.f,Rise+Range(-145,225));
   const float Width=Range(195,440);
   ScatterGrass(X,AtY,Width,Range(66,158));
  }
  if(I%3!=1)for(int32 J=0;J<3;++J){
   const float AtY=Y+Range(-165,165);
   const float X=7000.f-Cove::ShoreX(AtY)+Range(-52,112);
   Outcrop(X,AtY,Range(67,185)*(1.f-.23f*J));
  }
 }

 // Low bankside patches and pebble seams. Leave a footpath at the three
 // player starts and keep everything in the walkable area below knee height.
 for(int32 I=0;I<31;++I){
  const float Y=-2260+I*150+Range(-61,61);
  const float Inset=Range(62,535);
  for(int32 J=0;J<6;++J){
   const float AtY=Y+Range(-92,92);
   const float X=Cove::ShoreX(AtY)-FMath::Max(36.f,Inset+Range(-85,85));
   if(FMath::Abs(X+420)<115 && FMath::Abs(AtY-1600.f*FMath::RoundToFloat(AtY/1600.f))<100)continue;
   const float Width=Range(54,124);
   ScatterGrass(X,AtY,Width,Range(17,39)*(1.f-.065f*J));
  }
  if(I%3==0)for(int32 J=0;J<3;++J){
   const float AtY=Y+Range(-58,58);
   const float X=Cove::ShoreX(AtY)-Range(15,88);
   Outcrop(X,AtY,Range(9,27));
  }
 }
 // The snag rests on a small half-submerged shelf, clear of the cast lane.
 for(int32 I=0;I<6;++I){
  const float T=I/5.f;
  const FVector At(1175+T*210,-527+T*128,-8);
  Place(I%2?Rock:Stone,At,FVector(79,63,Range(22,53)),Range(-18,18));
  Tufts.Emplace(FRotator(0,Range(0,360),0),At+FVector(15,1,9),FVector(.74,.72,.74));
 }
 // The same structure anchors are used by FCoverProbe for real snags.
 Wood->AddInstance(FTransform(FVector(-5630,110,0)),true);
 for(const FVector At:{FVector(-6620,-1960,0),FVector(-6700,1230,0),FVector(-5470,6230,0)})
  Reeds->AddInstance(FTransform(FRotator::ZeroRotator,At,FVector(.7)),true);
 for(int32 I=0;I<10;++I){
  const float H=Range(70,140);
  const FVector At(-4710+FMath::Cos(I*2.4f)*I*27,4670+FMath::Sin(I*2.4f)*I*20,-.19f*H);
  Place(I%2?Rock:Stone,At,FVector(H*1.7,H*1.28,H),Range(-17,17));
 }
 PlantWoodland();
 PlantPondFlora();
 if(Grass)Grass->AddInstances(Tufts,false,true,false);
 if(Birch)Birch->AddInstances(Saplings,false,true,false);
 if(Granite)Granite->AddInstances(Boulders,false,true,false);
 for(auto* Group:Pending){
  Group->BuildTreeIfOutdated(false,true);
  Group->bAutoRebuildTreeOnInstanceChanges=true;
 }
}
