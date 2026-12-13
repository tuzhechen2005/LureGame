#include "CoveEnvironment.h"
#include "CoveTerrain.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/Paths.h"

namespace {
// The near banks lie on the 40 cm part of SM_Watershed. At the transition
// from land to the steeper lake bed, the mesh cuts below the analytic lip.
// Use the lower of the two possible triangle splits to keep small roots and
// stones in contact whichever way the exporter triangulated a quad.
float MarginHeight(float X,float Y){
 const float X0=40.f*FMath::FloorToFloat(X/40.f),Y0=40.f*FMath::FloorToFloat(Y/40.f);
 const float U=(X-X0)/40.f,V=(Y-Y0)/40.f;
 const float A=Cove::Height(X0,Y0),B=Cove::Height(X0+40,Y0);
 const float C=Cove::Height(X0,Y0+40),D=Cove::Height(X0+40,Y0+40);
 const float Plane=A+(B-A)*U+(C-A)*V,Twist=A+D-B-C;
 return Plane+FMath::Min(Twist*FMath::Min(U,V),Twist*FMath::Max(0.f,U+V-1.f));
}

// A strand of angular stones breaks into smaller gravel toward its tip.
// The wet edge carries upright leaves, the dry edge shorter, splayed blades.
// Distances along a bank are offsets from the centre of its casting lane.
void DressMargins(TArray<FTransform>& Pebbles,TArray<FTransform>& Sedges,
                  TArray<FTransform>& Asters,TArray<FTransform>& Pads,TArray<FTransform>& LowCover){
 struct FBank {
  int32 Spot;
  float LaneY,BladeHeight,StoneSize;
  float Bars[5];
 };
 constexpr FBank Banks[]={
  {0,   72,.91f,1.00f,{-488,-281,-126, 87, 344}},
  {1,-1698,1.20f,.73f,{-536,-325,-146,246, 459}},
  {2, 1660,.59f,1.31f,{-432,-197,  32,325, 558}},
  {3, -400,.95f, .83f,{-561,-232, -76,164, 401}},
  {4, 5200,.64f,1.07f,{-398,-308, -66,132, 438}}
 };
 for(const auto& Bank:Banks){
  FRandomStream Seed(85313+Bank.Spot*719);
  auto Between=[&](float A,float B){return Seed.FRandRange(A,B);};
  const auto& Basin=Cove::Basin(Bank.Spot);
  const float Side=Bank.Spot<3?-1.f:1.f;
  auto Ground=[&](float Along,float Dry){
   const float Y=Bank.LaneY+Along;
   const float X=Basin.X+Side*(Basin.RX*FMath::Sqrt(1.f-FMath::Square((Y-Basin.Y)/Basin.RY))+Dry);
   return FVector(X,Y,MarginHeight(X,Y));
  };
  for(float Bar:Bank.Bars){
   const float Offset=Between(2.f,58.f),Slant=Between(-.65f,.65f),Length=Between(55.f,121.f);
   const int32 Count=Seed.RandRange(5,7);
   for(int32 I=0;I<Count;++I){
    const float T=float(I)/(Count-1);
    const float Along=Bar+Length*(T-.5f)+Between(-9,9);
    const float Dry=Offset+Length*(T-.5f)*Slant+Between(-26,27);
    FVector P=Ground(Along,Dry);
    // ScanRock2 has a 200 x 197 x 104 cm box. Rotate its broad face
    // with the shelf and sink the pivot, leaving only a low broken crest.
    const float Width=Bank.StoneSize*FMath::Lerp(33.f,6.f,T)*Between(.66f,1.19f);
    const float Thick=Width*Between(.23f,.54f);
    if(P.Z<-.50f*Thick)continue;
    const FVector Up=FVector(MarginHeight(P.X-12,P.Y)-MarginHeight(P.X+12,P.Y),
                            MarginHeight(P.X,P.Y-12)-MarginHeight(P.X,P.Y+12),24).GetSafeNormal();
    const float Roll=Between(-15,14),Turn=Between(-180,180);
    const FQuat Pose=FQuat::FindBetweenNormals(FVector::UpVector,Up)*FRotator(0,Turn,Roll).Quaternion();
    P.Z-=.10f*Thick;
    Pebbles.Emplace(Pose,P,FVector(Width/200.f,Width*Between(.53f,.99f)/197.f,Thick/104.f));
   }
   // Broad clear gaps at hand level and along the retrieve. Even here,
   // a little ground cover sits between the larger exposed stones.
   const float Edge=Between(-43,15);
   const int32 Fans=Seed.RandRange(5,10);
   for(int32 J=0;J<Fans;++J){
    const float Along=Bar+Between(-85,85);
    const bool Low=FMath::Abs(Along)<157.f;
    const float Dry=Low?Between(14,130):Edge+Between(-31,55);
    FVector P=Ground(Along,Dry);
    const float Height=(Low?.22f:Bank.BladeHeight)*Between(.54f,1.14f);
    if(P.Z< -Height*37.f)continue;
    const float Span=Between(.74f,1.31f)*(Low?.66f:1.f);
    P.Z-=3.7;
    Sedges.Emplace(FRotator(0,Between(-180,180),0),P,FVector(Span,.78f*Span,Height));
   }
   if((Bank.Spot==2 || Bank.Spot==1) && FMath::Abs(Bar)>180){
    for(int32 J=0;J<3;++J){
     const float Along=Bar+Between(-70,48);
     FVector P=Ground(Along,Between(79,159));
     P.Z-=2.2;
     const float Size=Between(.44f,.82f);
     Asters.Emplace(FRotator(0,Between(-180,180),0),P,FVector(Size));
    }
   }
  }
  // Thin runners between the isolated tall grass clumps. Sweeping patches
  // follow the bank's bend and taper into the soil on their exposed ends.
  // Use a separate stream to leave every existing shoreline prop in place.
  FRandomStream Cover(749157+Bank.Spot*937);
  auto Jitter=[&](float A,float B){return float(Cover.FRandRange(A,B));};
  const bool Lake=Bank.Spot<3;
  const float StanceX=Lake?-420.f:Bank.Spot==3?-4100.f:-3350.f;
  const float StanceY=Lake?(Bank.Spot==1?-1600.f:Bank.Spot==2?1600.f:0.f):Bank.LaneY;
  for(int32 Patch=0;Patch<16;++Patch){
   const float Root=Jitter(-553,553);
   const float Dry=Jitter(64,Lake?588:413);
   const float Curl=Jitter(-71,71),Slant=Jitter(-.62f,.62f);
   const float Span=Jitter(73,171),Height=Jitter(.15f,.31f);
   const int32 Count=Cover.RandRange(6,11);
   for(int32 I=0;I<Count;++I){
    const float T=Jitter(-1,1);
    const float Along=Root+T*Span;
    const float Drift=Dry+Slant*Span*T+Curl*T*T+Jitter(-34,34);
    if(Drift<21.f)continue;
    FVector P=Ground(Along,Drift);
    if(FVector::DistSquared2D(P,FVector(StanceX,StanceY,0))<FMath::Square(75.f) ||
       Cove::PathDistance(P.X,P.Y)<88.f)continue;
    const float Rise=Height*(1.f-.44f*T*T)*Jitter(.78f,1.14f);
    const float Width=Jitter(.28f,.55f)*(1.f-.25f*T*T);
    const FVector Normal=FVector(MarginHeight(P.X-15,P.Y)-MarginHeight(P.X+15,P.Y),
                                MarginHeight(P.X,P.Y-15)-MarginHeight(P.X,P.Y+15),30).GetSafeNormal();
    const FQuat Rotation=FQuat::FindBetweenNormals(FVector::UpVector,Normal)*
                         FQuat(FVector::UpVector,Jitter(-PI,PI));
    P.Z-=1.4;
    LowCover.Emplace(Rotation,P,FVector(Width,Width*Jitter(.63f,1.1f),Rise));
   }
  }
 }
 // Loose, flowerless rafts in the lee of the snag and the two reed beds.
 // Keep the actual attack lanes and the point's exposed water open.
 const FVector2f Shelters[]={{1030,-590},{1350,-670},{415,-2110},{748,-1350},{1030,-2520}};
 FRandomStream Floating(413112);
 for(const FVector2f& Root:Shelters){
  const int32 Count=Floating.RandRange(3,5);
  const float Direction=Floating.FRandRange(-.73f,.58f);
  for(int32 I=0;I<Count;++I){
   const float X=Root.X+I*67.f+Floating.FRandRange(-10,10);
   const float Y=Root.Y+Direction*I*67.f+Floating.FRandRange(-36,36);
   if(Cove::Basin(0).Distance(X,Y)>-82.f)continue;
   const float Size=Floating.FRandRange(.51f,.79f)-.047f*I;
   const float Tilt=Floating.FRandRange(-180,180);
   Pads.Emplace(FRotator(0,Tilt,0),FVector(X,Y,Floating.FRandRange(.78f,1.53f)),FVector(Size));
  }
 }
}
}

void ACoveEnvironment::PlantPondFlora(){
 FRandomStream Stream(619227);
 auto Range=[&](float Lo,float Hi){return Stream.FRandRange(Lo,Hi);};
 auto OnContour=[](int32 Spot,float Degrees,float Offset){
  const auto& Lake=Cove::Basin(Spot);
  const float Theta=FMath::DegreesToRadians(Degrees);
  const float R=1.f+Offset/Lake.RX;
  return FVector(Lake.X+Lake.RX*R*FMath::Cos(Theta),Lake.Y+Lake.RY*R*FMath::Sin(Theta),0);
 };
 TArray<FTransform> Pads,Lilies,Flags,Sedges,Asters,Pebbles;

 // Small colonies in quiet coves. A pad mat has a gap at the origin for
 // an optional flower. Separate centres prevent the shiny blades z-fighting.
 struct FPool {float Angle,Depth;int32 Count;};
 constexpr FPool Pools[]={{13,332,6},{-15,425,7},{24,620,4},{-29,290,4},
  {63,185,6},{-88,195,5},{127,270,5},{161,310,6},{-146,220,5},{-119,190,4}};
 for(const auto& Pocket:Pools){
  const FVector Root=OnContour(3,Pocket.Angle,-Pocket.Depth);
  for(int32 I=0;I<Pocket.Count;++I){
   const float A=I*2.399963f+Pocket.Angle;
   const float Radius=108.f*FMath::Sqrt(float(I));
   FVector P=Root+FVector(FMath::Cos(A),FMath::Sin(A),0)*Radius;
   if(Cove::Basin(3).Distance(P.X,P.Y)>-110.f)continue;
   if(P.X>-6600 && FMath::Abs(P.Y+400)<355.f)continue;
   if(FVector::DistSquared2D(P,FVector(-5630,110,0))<FMath::Square(226.f))continue;
   const float Size=Range(.73f,1.18f)*(1.f-.044f*I);
   P.Z=Range(.82f,1.44f);
   const FRotator Turn(0,Range(-180,180),0);
   Pads.Emplace(Turn,P,FVector(Size));
   if(I==0 || Stream.FRand()<.43f){
    const float Bloom=Size*Range(.88f,1.33f);
    Lilies.Emplace(FRotator(0,Range(-180,180),0),P,FVector(Bloom));
   }
  }
 }

 // The second pond has a cold gravel margin. The irises root in the
 // saturated band, short asters on the dry side, with gaps between drifts.
 auto Rooted=[&](TArray<FTransform>& Plants,FVector P,float Size,float Sink){
  P.Z=Cove::Height(P.X,P.Y)-Sink;
  const float Width=Size*Range(.77f,1.20f);
  const float Height=Size*Range(.83f,1.08f);
  Plants.Emplace(FRotator(0,Range(-180,180),0),P,FVector(Width,Size,Height));
 };
 constexpr float Drifts[]={-10,11,-17,26,49,-62,92,134,154,171,-158,-114};
 for(const float Angle:Drifts){
  const int32 Plants=FMath::Abs(Angle)<30?5:3;
  for(int32 I=0;I<Plants;++I){
   const float At=Angle+(I-Plants*.5f)*1.77f+Range(-.52f,.52f);
   const float Size=Range(.76f,1.27f);
   const FVector Root=OnContour(4,At,Range(-41.f,32.f));
   if(Root.X>-5270 && FMath::Abs(Root.Y-5200)<186.f)continue;
   Rooted(Flags,Root,Size,1.4f);
   Rooted(Sedges,OnContour(4,At+.97f,Range(-46.f,26.f)),Size,2.2f);
   if(I%2!=0)continue;
   const FVector Bank=OnContour(4,At,Range(27.f,86.f));
   Rooted(Asters,Bank,Size*1.08f,1.5f);
   // Retain one accent stone per iris pocket and spend the rest on
   // short-range gravel across all five banks.
   const float A=Range(-PI,PI),Scale=Range(.065f,.15f);
   const FVector Pebble=Bank+FVector(FMath::Cos(A),FMath::Sin(A),0)*Range(15.f,28.f);
   Rooted(Pebbles,Pebble,Scale,2.f);
  }
 }
 TArray<FTransform> LowCover;
 LowCover.Reserve(680);
 DressMargins(Pebbles,Sedges,Asters,Pads,LowCover);
 auto Batch=[&](const TCHAR* Name,const TArray<FTransform>& Items,int32 Far,bool Cast=true){
  const FString Path=FString::Printf(TEXT("%s.%s"),Name,*FPaths::GetCleanFilename(Name));
  auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
  if(!Mesh || Items.IsEmpty())return;
  auto* Hism=NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
  Hism->SetupAttachment(RootComponent);Hism->SetStaticMesh(Mesh);
  Hism->SetCanEverAffectNavigation(false);
  Hism->SetAffectDistanceFieldLighting(false);
  if(!Cast)Hism->SetCastShadow(false);
  Hism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Hism->SetGenerateOverlapEvents(false);Hism->SetCullDistances(Far-620,Far);
  Hism->RegisterComponent();Hism->AddInstances(Items,false,true,false);
 };
 Batch(TEXT("/Game/Fishing/PondFlora/SM_LilyPads"),Pads,4600);
 Batch(TEXT("/Game/Fishing/PondFlora/SM_WaterLily"),Lilies,4200);
 Batch(TEXT("/Game/Fishing/PondFlora/SM_BlueFlag"),Flags,4150);
 Batch(TEXT("/Game/Fishing/PondFlora/SM_SedgeFan"),Sedges,4000);
 Batch(TEXT("/Game/Fishing/PondFlora/SM_SedgeFan"),LowCover,1730,false);
 Batch(TEXT("/Game/Fishing/PondFlora/SM_StoneAster"),Asters,3100);
 Batch(TEXT("/Game/LureArt/SM_ScanRock2"),Pebbles,1390);
 UE_LOG(LogTemp,Display,TEXT("COVE_MARGINS gravel=%d sedges=%d low_cover=%d"),Pebbles.Num(),Sedges.Num(),LowCover.Num());
 UE_LOG(LogTemp,Display,TEXT("POND_FLORA pads=%d blooms=%d iris=%d aster=%d"),Pads.Num(),Lilies.Num(),Flags.Num(),Asters.Num());
}
