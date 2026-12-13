#include "CoveEnvironment.h"
#include "CoveTerrain.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

bool ACoveEnvironment::TrailsLoaded() const {
 return Terrain && Terrain->GetStaticMesh() && Terrain->GetStaticMesh()->GetName()==TEXT("SM_Watershed")
  && Trunks.Num()>80 && Water->GetComponentLocation().X<-8100;
}

// Use horizontal disks for the upright stems. Players slide around the
// trunk while the ground remains tied to the analytic height function.
void ACoveEnvironment::ClearTrunks(FVector& P) const {
 for(const auto& Stem:Trunks){
  const FVector2f D(P.X-Stem.X,P.Y-Stem.Y);
  const float Radius=Stem.Z+29.f;
  if(D.SizeSquared()>=Radius*Radius)continue;
  const FVector2f Offset=D.IsNearlyZero()?FVector2f(Radius,0):D.GetSafeNormal()*Radius;
  P.X=Stem.X+Offset.X;P.Y=Stem.Y+Offset.Y;
 }
}

void ACoveEnvironment::PlantWoodland(){
 auto Group=[&](const TCHAR* Name,bool Cast=true){
  auto* Out=NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
  Out->SetupAttachment(RootComponent);
  Out->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Name));
  Out->SetCanEverAffectNavigation(false);
  Out->SetGenerateOverlapEvents(false);
  Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  if(!Cast){
   Out->SetCastShadow(false);
   Out->SetAffectDistanceFieldLighting(false);
  }
  Out->RegisterComponent();
  return Out;
 };
 auto* Birch=Group(TEXT("/Game/Fishing/Trails/SM_BirchLOD.SM_BirchLOD"));
 if(!Birch->GetStaticMesh())Birch->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LureArt/SM_Birch.SM_Birch")));
 auto* Leaves=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/Field/M_FieldLeaves.M_FieldLeaves"));
 if(Leaves)Birch->SetMaterial(1,Leaves);
 // The profile was authored around the world origin. It has no gameplay
 // collision, distance-field contribution or moving sun shadow.
 auto* RidgeMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Fishing/Field/SM_FieldRidgeline.SM_FieldRidgeline"));
 if(RidgeMesh){
  auto* Ridge=NewObject<UStaticMeshComponent>(this);
  Ridge->SetupAttachment(RootComponent);
  Ridge->SetAbsolute(true,true,true);
  Ridge->SetWorldTransform(FTransform::Identity);
  Ridge->SetStaticMesh(RidgeMesh);
  Ridge->SetCanEverAffectNavigation(false);
  Ridge->SetGenerateOverlapEvents(false);
  Ridge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Ridge->SetCastShadow(false);
  Ridge->SetAffectDistanceFieldLighting(false);
  Ridge->RegisterComponent();
 }
 auto* Fronds=Group(TEXT("/Game/Fishing/Trails/SM_Fronds.SM_Fronds"));
 auto* Grass=Group(TEXT("/Game/LureArt/SM_Grass.SM_Grass"));
 auto* Understory=Group(TEXT("/Game/LureArt/SM_Grass.SM_Grass"),false);
 auto* Rocks=Group(TEXT("/Game/LureArt/SM_ScanRock2.SM_ScanRock2"));
 auto* Amber=Group(TEXT("/Game/Fishing/Trails/SM_Blaze.SM_Blaze"));
 auto* Blue=Group(TEXT("/Game/Fishing/Trails/SM_Blaze.SM_Blaze"));
 if(Blue->GetStaticMesh())Blue->SetMaterial(Blue->GetStaticMesh()->GetMaterialIndex(TEXT("Paint")),
  LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/Trails/M_Blue.M_Blue")));
 Fronds->SetCullDistances(2600,4500);Grass->SetCullDistances(3200,5400);
 Understory->SetCullDistances(3200,5400);
 TArray<FTransform> Stems,Bracken,Tufts,Fill,Stones;
 Stems.Reserve(360);Bracken.Reserve(800);Tufts.Reserve(1700);Fill.Reserve(4500);
 FRandomStream Stream(913705);
 auto Rand=[&](float A,float B){return Stream.FRandRange(A,B);};
 auto Land=[&](float X,float Y,float Embed=0.f){return FVector(X,Y,Cove::Height(X,Y)-Embed);};
 auto PondDistance=[](float X,float Y){
  return FMath::Min(Cove::Basin(3).Distance(X,Y),Cove::Basin(4).Distance(X,Y));
 };
 // The trail forks under two blazes. Face each marker back down the
 // approach, outside both the walking line and the angler's camera.
 for(int32 Index:{3,4}){
  const auto Route=Cove::Route(Index);
  for(int32 I=1;I<Route.Num()-1;++I){
   const FVector2f Forward=(Route[I]-Route[I-1]).GetSafeNormal();
   const FVector2f Offset(-Forward.Y,Forward.X);
   const float Side=(Index==3?-1.f:1.f)*(I==Route.Num()-2?242.f:158.f);
   // At the fork the usual outside marker sits directly on the blue
   // approach. Keep it on the south verge for travel in both directions.
   const FVector2f Pt=Route[I]+Offset*((Index==3 && I==2)?-Side:Side);
   const FRotator Facing=FVector(-Forward.X,-Forward.Y,0).Rotation();
   const FVector Base=Land(Pt.X,Pt.Y);
   (Index==3?Amber:Blue)->AddInstance(FTransform(Facing,Base),true);
   Trunks.Emplace(Pt.X,Pt.Y,12);
  }
 }
 TArray<FVector2f> Crowns;
 Crowns.Reserve(1250);
 for(auto* GroupRef:Groups){
  if(!GroupRef || !GroupRef->GetStaticMesh() || GroupRef->GetStaticMesh()->GetName()!=TEXT("SM_Birch"))continue;
  // The authored lake and new paths share one canopy mesh. Never shorten
  // tree draw distances or switch off the shadows that reach across water.
  if(Birch->GetStaticMesh()){
   GroupRef->SetMobility(EComponentMobility::Movable);
   GroupRef->SetStaticMesh(Birch->GetStaticMesh());
   if(Leaves)GroupRef->SetMaterial(1,Leaves);
  }
  for(int32 I=0;I<GroupRef->GetInstanceCount();++I){
   FTransform T;GroupRef->GetInstanceTransform(I,T,true);
   const FVector P=T.GetLocation();
   Crowns.Emplace(P.X,P.Y);
   if(P.X<2200)Trunks.Emplace(P.X,P.Y,22*T.GetScale3D().Z);
  }
 }
 // Vary spacing at glades and ridges. Leave the eastern approaches to
 // both ponds open so a distant glimpse of water appears through the trees.
 for(int32 I=0;I<920 && Stems.Num()<255;++I){
  const float X=Rand(-11300,-1270),Y=Rand(-5800,9450);
  const float Bank=PondDistance(X,Y);
  if(Bank<215 || Cove::PathDistance(X,Y)<276)continue;
  if(X>-4900 && X<-3300 && FMath::Abs(Y+400)<550)continue;
  if(X>-3900 && X<-2630 && FMath::Abs(Y-5200)<470)continue;
  const float Spacing=465+143*FMath::Sin(X*.0024f-Y*.0015f);
  bool Crowded=false;
  for(const auto& Trunk:Trunks)if(FMath::Square(Trunk.X-X)+FMath::Square(Trunk.Y-Y)<Spacing*Spacing){Crowded=true;break;}
  if(Crowded)continue;
  const float Scale=Rand(.68f,1.38f)*(Y>3150?1.16f:1.f);
  Trunks.Emplace(X,Y,21*Scale);
  const float Width=Scale*Rand(.78f,1.12f);
  Stems.Emplace(FRotator(0,Rand(0,360),0),Land(X,Y,17*Scale),FVector(Width,Width,Scale));
 }
 // Keep the wooded approach narrow, with staggered trunks on both sides
 // of the two paths and dense clusters on the high ridgeline.
 for(int32 Id:{3,4}){
  const auto Trail=Cove::Route(Id);
  for(int32 J=1;J<Trail.Num();++J){
   const FVector2f V=Trail[J]-Trail[J-1];
   const FVector2f N=FVector2f(-V.Y,V.X).GetSafeNormal();
   for(int32 I=0;I<10;++I){
    const FVector2f Pt=Trail[J-1]+V*Rand(0,1)+N*Rand(255,740)*(I%2?1.f:-1.f);
    if(Pt.X>-1170 || Cove::PathDistance(Pt.X,Pt.Y)<245 || PondDistance(Pt.X,Pt.Y)<415)continue;
    bool Clear=true;
    for(const auto& Stem:Trunks)if(FVector2f::DistSquared(Pt,FVector2f(Stem.X,Stem.Y))<FMath::Square(212.f)){Clear=false;break;}
    if(!Clear)continue;
    const float S=Rand(.7f,1.48f);
    Trunks.Emplace(Pt.X,Pt.Y,22*S);
    const float Width=Rand(1.01f,1.28f)*S;
    Stems.Emplace(FRotator(0,Rand(0,360),0),Land(Pt.X,Pt.Y,16*S),FVector(Width,Width,S));
   }
  }
 }
 for(int32 I=0;I<45;++I){
  const float X=Rand(-10600,-8430),Y=Rand(-3500,9000);
  const float S=Rand(.62f,1.37f);
  Trunks.Emplace(X,Y,22*S);
  Stems.Emplace(FRotator(0,Rand(0,360),0),Land(X,Y,25*S),FVector(S,S,S*1.18f));
 }
 auto Patch=[&](float X,float Y,float Size,bool Fern,bool Cast){
  const FVector N=FVector(Cove::Height(X-30,Y)-Cove::Height(X+30,Y),Cove::Height(X,Y-30)-Cove::Height(X,Y+30),60).GetSafeNormal();
  const FQuat Rot=FQuat::FindBetweenNormals(FVector::UpVector,N)*FQuat(FVector::UpVector,Rand(0,2*PI));
  // Keep the tallest blade cluster in each patch and all ferns as casters.
  // Overlapping fill still receives shade and has exactly the same LOD range.
  (Fern?Bracken:Cast?Tufts:Fill).Emplace(Rot,Land(X,Y,2.5f),FVector(Size,Size,Size*Rand(.72f,1.22f)));
 };
 for(int32 I=0;I<1530;++I){
  float X=Rand(-9700,-1100),Y=Rand(-3860,8000);
  if(I<850){
   const int32 Id=I%2?3:4;
   const auto& Lake=Cove::Basin(Id);
   const float A=Rand(-PI,PI),R=Rand(1.025f,1.68f);
   X=Lake.X+Lake.RX*FMath::Cos(A)*R;
   Y=Lake.Y+Lake.RY*FMath::Sin(A)*R;
  }
  const float Bank=PondDistance(X,Y),Track=Cove::PathDistance(X,Y);
  if(Bank<15 || Track<155)continue;
  const float S=Rand(.58f,1.45f);
  for(int32 J=0;J<4;++J){
   const float Px=X+Rand(-87,87),Py=Y+Rand(-87,87);
   if(PondDistance(Px,Py)>3 && Cove::PathDistance(Px,Py)>104)
    Patch(Px,Py,S*(1.f-.085f*J),J==0 && I%3==0,J==0);
  }
  if(I%6==0){
   const float Size=Rand(.11f,.5f);
   Stones.Emplace(FRotator(Rand(-12,12),Rand(-180,180),0),Land(X,Y,Size*9),FVector(Size,Size*.77,Size*.8));
  }
 }
 for(int32 Id:{3,4}){
  auto Route=Cove::Route(Id);
  for(int32 J=1;J<Route.Num();++J){
   const FVector2f V=Route[J]-Route[J-1];
   const FVector2f N=FVector2f(-V.Y,V.X).GetSafeNormal();
   for(int32 K=0;K<93;++K){
    const FVector2f P=Route[J-1]+V*Rand(0,1)+N*Rand(126,575)*(K%2?1.f:-1.f);
    if(Cove::PathDistance(P.X,P.Y)>99)Patch(P.X,P.Y,Rand(.55f,1.52f),K%4==0,true);
   }
  }
 }
 Birch->AddInstances(Stems,false,true,false);Grass->AddInstances(Tufts,false,true,false);
 Understory->AddInstances(Fill,false,true,false);
 Fronds->AddInstances(Bracken,false,true,false);Rocks->AddInstances(Stones,false,true,false);

 // An independent stream leaves every playable tree, trail and rock in
 // place. The groves wind around open gullies, with smaller trees on their
 // edges. Limit the background to the real bounds of the watershed mesh.
 for(const FTransform& Stem:Stems){
  const FVector P=Stem.GetLocation();
  Crowns.Emplace(P.X,P.Y);
 }
 struct FGrove {float X,Y,Width,Depth;int32 Count;};
 constexpr FGrove Groves[]={
  // Lower spurs and broken skyline across the main lake.
  { 8380,-8920,1570,1690,17},{11200,-8410,1810,1540,15},
  { 7230,-6360,1290,1690,17},{ 9730,-5920,1790,1320,24},
  {12110,-4500,1220,2040,18},{ 7920,-3630,1170,1860,23},
  {10020,-2790,1710,1180,21},{11690,-1120,1430,1850,20},
  { 8020, -410,1090,1780,18},{ 9500, 1000,1540,1280,16},
  {12250, 2390,1090,1980,17},{ 7590, 2880, 940,1580,17},
  { 9590, 4520,1740,1430,22},{12040, 5940,1240,1710,16},
  { 7200, 6400,1510,1610,19},{10210, 8470,1920,1770,18},
  { 7340, 9530,1140,1000,12},
  // Islands of darker needles in the birches toward the side views.
  { 4150,-7650,2230,1510,16},{  440,-8370,1990,1540,13},
  { 3790, 7990,1910,1670,17},{ -780, 9370,2310,1010,11},
  // On the high ground behind both ponds, well beyond the walkable rim.
  {-9950,-4390,1900,2010,14},{-10830,-1330,1260,1570,16},
  {-10360, 1780,1110,1650,13},{-10950, 4570,1420,1740,16},
  {-9840, 7070,1530,1560,13},{-6720, 9500,2040,1250,16}
 };
 FRandomStream Forest(718253);
 auto Sample=[&](float A,float B){return float(Forest.FRandRange(A,B));};
 // The short shape is reserved for the nearer forest edge. Only this
 // batch casts shadows. Tall silhouettes remain visible at all distances.
 TArray<FTransform> Firs[3];
 int32 Eastern=0;
 for(const auto& Grove:Groves){
  const float Drift=Sample(-.36f,.36f);
  int32 Accepted=0;
  for(int32 Try=0;Try<Grove.Count*7 && Accepted<Grove.Count;++Try){
   const float Angle=Sample(-PI,PI),R=FMath::Sqrt(Sample(0,1));
   const float Y=Grove.Y+Grove.Depth*R*FMath::Sin(Angle);
   const float X=Grove.X+Grove.Width*R*FMath::Cos(Angle)+(Y-Grove.Y)*Drift;
   if(X<-12400 || X>13200 || FMath::Abs(Y)>10500)continue;
   if(X>-9630 && X<1260 && Y>-4050 && Y<8120)continue;
   const float Bank=FMath::Min(Cove::Basin(0).Distance(X,Y),PondDistance(X,Y));
   if(Bank<480.f)continue;
   const FVector2f Point(X,Y);
   const float Clearance=Sample(289,401);
   bool Occupied=false;
   for(const auto& Other:Crowns){
    if(FVector2f::DistSquared(Point,Other)<Clearance*Clearance){Occupied=true;break;}
   }
   if(Occupied)continue;
   Crowns.Add(Point);
   ++Accepted;
   if(X>=7000)++Eastern;
   const int32 Shape=Bank<2120.f && Forest.FRand()<.67f?2:(Forest.FRand()<.64f-.32f*R?0:1);
   const float Height=Sample(.81f,1.26f)*(1.08f-.16f*R);
   const float Width=Height*Sample(.82f,1.15f);
   const float Yaw=Sample(-180,180),Lean=Sample(-3.1f,3.1f);
   Firs[Shape].Emplace(FRotator(Lean,Yaw,0),Land(X,Y,19.f*Height),FVector(Width,Width,Height));
  }
 }
 constexpr const TCHAR* FirPaths[]={
  TEXT("/Game/Fishing/Field/SM_FieldFirA.SM_FieldFirA"),
  TEXT("/Game/Fishing/Field/SM_FieldFirB.SM_FieldFirB"),
  TEXT("/Game/Fishing/Field/SM_FieldFirC.SM_FieldFirC")
 };
 int32 Planted=0;
 for(int32 I=0;I<3;++I){
  auto* Fir=Group(FirPaths[I],I==2);
  if(!Fir->GetStaticMesh() || Firs[I].IsEmpty())continue;
  Fir->AddInstances(Firs[I],false,true,false);
  Planted+=Fir->GetInstanceCount();
 }
 UE_LOG(LogTemp,Display,TEXT("FIELD_FOREST trees=%d east=%d fir_a=%d fir_b=%d fir_c_casters=%d ridge=%d leaves=%d"),
  Planted,Eastern,Firs[0].Num(),Firs[1].Num(),Firs[2].Num(),RidgeMesh!=nullptr,Leaves!=nullptr);
 UE_LOG(LogTemp,Display,TEXT("TRAIL_FOREST trees=%d ferns=%d grass=%d posts=%d grass_casters=%d tree_mesh=%s"),
  Stems.Num(),Bracken.Num(),Tufts.Num()+Fill.Num(),Amber->GetInstanceCount()+Blue->GetInstanceCount(),
  Tufts.Num(),*GetNameSafe(Birch->GetStaticMesh()));
}
