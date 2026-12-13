#include "FishingVisuals.h"
#include "CoveTerrain.h"
#include "PondLegends.h"
#include "LureSave.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace {
struct FFeedingProfile {
 float LureFit[5]; // minnow, worm, spinner, popper, jig
 float PreferredSpeed,DepthRange,ChaseSpeed; // cm and cm/s
 float Stop,Restart,Twitch;
};
const FFeedingProfile& FeedingProfile(int32 Species){
 static constexpr FFeedingProfile Profiles[]={
  // Bass ambush a suspended lure. Perch pick up a softly hopped bait.
  {{1.f,.90f,.63f,1.f,.78f},180.f,170.f,275.f,.49f,.22f,.40f},
  {{.68f,1.f,.85f,.48f,1.f},100.f,140.f,230.f,.32f,.19f,.55f},
  // Pike chase a sudden acceleration. Trout respond to a fast restart.
  {{1.f,.46f,1.f,.84f,.52f},270.f,200.f,360.f,.17f,.55f,.35f},
  {{.80f,.57f,1.f,.45f,.94f},250.f,155.f,325.f,.26f,.46f,.28f}
 };
 return Profiles[FMath::Clamp(Species,0,3)];
}

float FeedingDepthGap(const FVector& Home,const FVector& Lure){
 const float Gap=FMath::Abs(Lure.Z-Home.Z);
 if(Lure.Z>=Home.Z)return Gap;
 // A resident can look down for a bait hopping along the lake bed. Allow
 // an excursion below its patrol depth, with a cost for the longer dive.
 const float Clearance=Lure.Z-Cove::Height(Lure.X,Lure.Y);
 return Clearance<0.f?MAX_flt:FMath::Min(Gap,Clearance+.18f*Gap);
}

// Both selection between neighbours and willingness to strike use the same
// depth/lure preferences. Even an unconventional pairing can earn a bite.
float PresentationFit(const FFeedingProfile& Profile,int32 LureType,float DepthGap){
 const float DepthFit=1.f-FMath::Clamp(DepthGap/Profile.DepthRange,0.f,1.f);
 return .18f+.48f*Profile.LureFit[FMath::Clamp(LureType,0,4)]+.34f*DepthFit;
}
}

ALureFish::ALureFish(){
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bass"));Body->SetupAttachment(RootComponent);
 Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LureArt/SM_BassBody_Refined.SM_BassBody_Refined")));
 Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Tail=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tail"));Tail->SetupAttachment(Body);Tail->SetRelativeLocation(FVector(-22.5f,0,0));
 Tail->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/LureArt/SM_BassTail.SM_BassTail")));Tail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 for(auto* Part:{Body,Tail}){
  Part->SetCanEverAffectNavigation(false);
  Part->SetGenerateOverlapEvents(false);
  // Tiny moving swimmers contribute little to the global distance field.
  // Keep their direct shadows for the underwater and catch views.
  Part->SetAffectDistanceFieldLighting(false);
  // Widen only the render bounds for the travelling wave, especially on
  // the thin caudal fin. The mesh extents used for LengthCm stay untouched.
  Part->SetBoundsScale(Part==Tail?1.75f:1.13f);
 }
}
void ALureFish::Initialize(FVector InHome,float Offset){
 Home=InHome;Seed=Offset;Age=Offset;
 StrokePhase=FMath::Fmod(Offset*2.31f,2.f*PI);SwimEffort=.2f;SwimBank=0;
 HabitatIndex=-1;NoticeRadius=1800;TerritoryRadius=0;Wariness=0;
 EncounterCount=0;LastPopulationEncounter=0;LegendId=-1;bLastReleased=false;
 LastBait=-1;Recognition=0;
 ResetEncounter();
 SetActorLocation(Home);
 SetActorHiddenInGame(false);
}
void ALureFish::ConfigureHabitat(int32 Index,float InNoticeRadius,float InTerritoryRadius){
 HabitatIndex=FMath::Clamp(Index,0,4);
 NoticeRadius=FMath::Clamp(InNoticeRadius,650.f,1100.f);
 TerritoryRadius=FMath::Max(InTerritoryRadius,NoticeRadius);
}
void ALureFish::MarkLegend(int32 Id){
 if(Id<0 || Id>PondLegends::GiantId)return;
 const auto& Profile=PondLegends::Profile(Id);
 LegendId=Id;
 Weight=Profile.Weight;
 SizeFactor=FMath::Pow(Weight/(Species==0?1.5f:3.2f),1.f/3.f);
 SetActorScale3D(FVector(SizeFactor));
 if(Id==PondLegends::GiantId){
  // Retain the dark spotted pike skin and a deeper tail silhouette.
  Tail->SetRelativeScale3D(FVector(1.08,1,1.16));
 }else if(Id==0){
  Tail->SetRelativeScale3D(FVector(.82,1,.94));
  if(auto* Torn=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/JourneyFish/M_KingTail.M_KingTail")))
   Tail->SetMaterial(0,Torn);
 }else if(auto* Pearl=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/JourneyFish/M_GhostPike.M_GhostPike"))){
  Body->SetMaterial(0,Pearl);Tail->SetMaterial(0,Pearl);
 }
}
void ALureFish::RememberBait(int32 Type){
 LastBait=Type;Recognition=1.f;
}
float ALureFish::BaitRecognition(int32 Type) const {
 return Type==LastBait?Recognition:0.f;
}
float ALureFish::RestAfterEncounter(bool Released) const {
 const float Variation=.5f+.5f*FMath::Sin(Seed*2.13f+(EncounterCount+1)*1.17f);
 return HabitatIndex<0?6.f:(Released?55.f+30.f*Variation:22.f+14.f*Variation);
}
void ALureFish::RestoreMemory(const FLegendMemory& Memory){
 EncounterCount=LastPopulationEncounter=FMath::Clamp(Memory.Meetings,0,1000000);
 LastBait=FMath::Clamp(Memory.Bait,-1,4);
 Cooldown=FMath::Clamp(Memory.Rest,0.f,85.f);
 Wariness=FMath::Clamp(Memory.Caution,0.f,1.f);
 Recognition=FMath::Clamp(Memory.Recognition,0.f,1.f);
 Behavior=Cooldown>0?EFishBehavior::Escaping:EFishBehavior::Patrol;
}
FLegendMemory ALureFish::CaptureMemory() const {
 FLegendMemory Memory;
 Memory.Meetings=EncounterCount;Memory.Bait=LastBait;
 Memory.Rest=Cooldown;Memory.Caution=Wariness;Memory.Recognition=Recognition;
 return Memory;
}
bool ALureFish::WakeVisible() const {return Wake && Wake->IsVisible();}
void ALureFish::ShowWake(float Strength){
 if(Strength<=0.f){
  if(WakeVisible())Wake->SetVisibility(false);
  return;
 }
 if(!Wake){
  Wake=NewObject<UStaticMeshComponent>(this,TEXT("PursuitWake"));
  Wake->SetupAttachment(RootComponent);Wake->SetAbsolute(true,true,true);
  Wake->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
  Wake->SetVisibility(false);Wake->SetCastShadow(false);
  Wake->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Wake->SetGenerateOverlapEvents(false);
  if(auto* Water=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Fishing/JourneyFish/M_PursuitShadow.M_PursuitShadow"))){
   WakeMaterial=UMaterialInstanceDynamic::Create(Water,this);
   Wake->SetMaterial(0,WakeMaterial);
  }
  Wake->RegisterComponent();
 }
 if(!WakeMaterial)return;
 // Project the back and bow wave onto the surface. The underwater camera
 // sees the original swimmer and never this shallow-water optical cue.
 FVector Centre=GetActorLocation();Centre.Z=1.25;
 const float Scale=FMath::Max(48.f,LengthCm())*.0155f;
 Wake->SetWorldTransform(FTransform(FRotator(0,GetActorRotation().Yaw,0),Centre,FVector(Scale*1.75f,Scale*1.43f,1)));
 WakeMaterial->SetScalarParameterValue(TEXT("Strength"),Strength);
 WakeMaterial->SetScalarParameterValue(TEXT("Beat"),FMath::Sin(StrokePhase-4.3f));
 if(!WakeVisible())Wake->SetVisibility(true);
}
bool ALureFish::CanRespondToLure(FVector Lure) const {
 if(Behavior==EFishBehavior::Hooked || Cooldown>0 || IsHidden())return false;
 if(HabitatIndex>=3){
  if(Cove::Basin(HabitatIndex).Distance(Lure.X,Lure.Y)>-65.f)return false;
  // The feeding station determines first contact. After that, the fish
  // can follow a rising lure towards the bank within its own territory.
  if(LegendId>=0 && Behavior==EFishBehavior::Patrol && !PondLegends::Profile(LegendId).CanDetect(Lure))return false;
 }else if(Lure.X<=50.f)return false;
 if(LegendId==PondLegends::GiantId && Behavior==EFishBehavior::Patrol && !PondLegends::Giant.CanDetect(Lure))return false;
 const float Radius=NoticeRadius*(1.f-.28f*Wariness);
 if(FVector::DistSquared(GetActorLocation(),Lure)>=FMath::Square(Radius))return false;
 // Deep residents must first see a presentation in their water column. A
 // follower may range within its patch, but cannot chase across the lake.
 const float DepthLimit=FeedingProfile(Species).DepthRange+(Behavior==EFishBehavior::Patrol?0.f:45.f);
 if(HabitatIndex>=0 && (FeedingDepthGap(Home,Lure)>DepthLimit ||
  FVector::DistSquared2D(Home,Lure)>FMath::Square(TerritoryRadius)))return false;
 return true;
}
float ALureFish::ResponseScore(FVector Lure,const FLurePresentation& Presentation) const {
 if(Behavior==EFishBehavior::Attacking)return 0.f;
 const float Fit=PresentationFit(FeedingProfile(Species),Presentation.LureType,FeedingDepthGap(Home,Lure));
 const float DistanceSq=FVector::DistSquared(GetActorLocation(),Lure);
 // Keep a follower in pursuit, but let a better match take over once it hesitates.
 float Priority=Behavior==EFishBehavior::Following?.22f:(Behavior==EFishBehavior::Hesitating?.85f:1.f);
 if(LegendId>=0){
  if(Presentation.LureType==PondLegends::Profile(LegendId).Lure){
   // A surface pop can be heard across the timber. A submerged flash has
   // a shorter advantage. Beyond the feeding station a closer neighbour
   // can get there first, even when using the named fish's favourite bait.
   const float Core=Species==0?395.f:225.f;
   const float Edge=FMath::SmoothStep(Core,Core+142.f,float(FVector::Dist2D(Home,Lure)));
   Priority*=Behavior==EFishBehavior::Following?.48f:FMath::Lerp(.10f,1.45f,Edge);
  }else Priority*=1.65f;
 }
 const float Familiarity=1.f-.36f*BaitRecognition(Presentation.LureType);
 return (DistanceSq+FMath::Square(240.f))*Priority/FMath::Square(Fit*Familiarity*(1.f-.4f*Wariness)*FeedingResponse(Lure,Presentation));
}
void ALureFish::FollowFeedingCast(FVector Position){
 if(LegendId>=0 || IsHidden() || Cooldown>0 || Behavior==EFishBehavior::Escaping)return;
 FeedingCastSeconds=6.f;
 FeedingCastOrigin=Position;
}
float ALureFish::FeedingResponse(FVector Lure,const FLurePresentation& Presentation) const {
 if(FeedingCastSeconds<=0.f)return 1.f;
 const auto& Profile=FeedingProfile(Species);
 const float Match=Profile.LureFit[FMath::Clamp(Presentation.LureType,0,4)];
 // A short advantage for a suitable lure moving through the feeding lane.
 // Detection, depth gates, pauses and commitment still use the normal AI.
 const float Near=1.f-FMath::SmoothStep(180.f,465.f,float(FVector::Dist2D(Lure,FeedingCastOrigin)));
 return 1.f+.14f*Near*FMath::SmoothStep(.60f,1.f,Match);
}
bool ALureFish::BeginSurfaceForage(){
 if(IsHidden() || HabitatIndex<0 || Behavior!=EFishBehavior::Patrol || Cooldown>0 || GetActorLocation().Z< -130.f)return false;
 SurfaceForageSeconds=6.f;SurfaceForageTarget=GetActorLocation();SurfaceForageTarget.Z=-10.f;return true;
}
bool ALureFish::StartleAt(FVector Splash,float Speed){
 // A heavy splash right over a shallow patrol can scatter it for a moment.
 // A normal presentation nearby, or vertically above a deep fish, is quiet.
 const FVector P=GetActorLocation();
 if(Speed<2350.f || P.Z<-72.f || IsHidden() || Cooldown>0 || Behavior!=EFishBehavior::Patrol ||
    FVector::DistSquared2D(P,Splash)>FMath::Square(96.f))return false;
 FVector Away=(P-Splash).GetSafeNormal2D();
 if(Away.IsNearlyZero())Away=(Home-P).GetSafeNormal2D();
 if(Away.IsNearlyZero())Away=-FVector::ForwardVector;
 FlightTarget=Cove::Constrain(P+Away*260.f,HabitatIndex,165.f);
 FlightTarget.Z-=43.f;
 FlightSeconds=.85f;Cooldown=2.6f;SurfaceForageSeconds=FeedingCastSeconds=0;
 Behavior=EFishBehavior::Escaping;
 return true;
}
void ALureFish::ResetEncounter(){
 ShowWake(0);
 LastPoseTime=-1;
 SurfaceForageSeconds=FlightSeconds=FeedingCastSeconds=0;
 Behavior=EFishBehavior::Patrol;
 InterestLevel=0;Curiosity=0;Cooldown=0;
 StrikeWindow=1;BiteStrength=1;
 RetrieveRunSeconds=0;PreviousPauseSeconds=0;PreviousRetrieveSpeed=0;
 PreviousTwitchAge=100;TwitchReactionCooldown=0;
 SameCadenceSeconds=0;CommitmentSeconds=0;bPauseRewarded=false;
}
bool ALureFish::Simulate(float Dt,FVector Lure,bool Attractive,const FLurePresentation& Presentation){
 if(Behavior==EFishBehavior::Hooked)return false;
 Dt=FMath::Max(0.f,Dt);
 SurfaceForageSeconds=FMath::Max(0.f,SurfaceForageSeconds-Dt);
 FeedingCastSeconds=FMath::Max(0.f,FeedingCastSeconds-Dt);
 Age+=Dt;
 Cooldown=FMath::Max(0.f,Cooldown-Dt);
 Wariness=FMath::Max(0.f,Wariness-Dt/150.f);
 Recognition=FMath::Max(0.f,Recognition-Dt/80.f);
 TwitchReactionCooldown=FMath::Max(0.f,TwitchReactionCooldown-Dt);
 CommitmentSeconds=FMath::Max(0.f,CommitmentSeconds-Dt);
 const FVector Pos=GetActorLocation();
 const float Distance=FVector::Distance(Pos,Lure);
 const float RetrieveSpeed=FMath::Max(0.f,Presentation.RetrieveSpeed);
 const float PauseSeconds=FMath::Max(0.f,Presentation.PauseSeconds);
 const float TwitchAge=FMath::Max(0.f,Presentation.TwitchAge);
 const bool Moving=RetrieveSpeed>=18.f;
 const bool WasMoving=PreviousRetrieveSpeed>=18.f;
 // A twitch is an edge, not a bonus applied every frame while its animation plays.
 const bool NewTwitch=TwitchAge<.28f &&
  (PreviousTwitchAge>=.28f || TwitchAge+.005f<PreviousTwitchAge);
 const bool Resumed=Moving && !WasMoving && PreviousPauseSeconds>=.35f && PreviousPauseSeconds<=3.5f;
 // Changing gear after an established run is a cue. Rapid toggling isn't.
 const bool SpeedChanged=Moving && WasMoving && FMath::Abs(RetrieveSpeed-PreviousRetrieveSpeed)>=55.f;
 const bool GearCue=SpeedChanged && RetrieveRunSeconds>=.65f;
 if(Moving){
  RetrieveRunSeconds=WasMoving && !SpeedChanged?RetrieveRunSeconds+Dt:Dt;
 }else if(PauseSeconds>4.f){
  RetrieveRunSeconds=0;
 }
 const bool Paused=!Moving && !bPauseRewarded && RetrieveRunSeconds>=.55f &&
  PauseSeconds>=.32f && PauseSeconds<=2.4f;

 FVector Target=Home+FVector(FMath::Sin(Age*.22f+Seed)*210,FMath::Cos(Age*.19f+Seed)*150,FMath::Sin(Age*.4f)*14);
 float Speed=55;
 const bool Engaged=Behavior==EFishBehavior::Following || Behavior==EFishBehavior::Hesitating || Behavior==EFishBehavior::Attacking;
 const bool CanNotice=Moving || TwitchAge<2.4f || (Engaged && InterestLevel>.04f);
 if(Attractive && CanRespondToLure(Lure) && CanNotice){
  SurfaceForageSeconds=0;
  const int32 FishType=FMath::Clamp(Species,0,3);
  const FFeedingProfile& Profile=FeedingProfile(FishType);
  if(Behavior!=EFishBehavior::Attacking){
   const float Fit=PresentationFit(Profile,Presentation.LureType,FeedingDepthGap(Home,Lure));
   const float SpeedFit=1.f-FMath::Clamp(FMath::Abs(RetrieveSpeed-Profile.PreferredSpeed)/185.f,0.f,1.f);
   const float Temperament=.5f+.5f*FMath::Sin(Seed*1.73f+FishType*.91f);
   const bool Favourite=LegendId>=0 && Presentation.LureType==PondLegends::Profile(LegendId).Lure;
   const float Familiarity=1.f-.36f*BaitRecognition(Presentation.LureType);
   const float Response=Fit*Familiarity*FMath::Clamp(Activity,.55f,1.5f)*(1.f-.35f*Wariness)*(Favourite?1.23f:1.f)*FeedingResponse(Lure,Presentation);
   // Give a distant fish time to approach before judging the repeated cadence.
   SameCadenceSeconds=Distance<600.f?SameCadenceSeconds+Dt:0.f;
   float Cue=0;
   if(NewTwitch && TwitchReactionCooldown<=0 && PreviousTwitchAge+Dt>=.55f){
    Cue=Profile.Twitch;
    TwitchReactionCooldown=.7f;
   }
   if(Paused){
    Cue=FMath::Max(Cue,Profile.Stop);
    bPauseRewarded=true;
   }
   if((Resumed && bPauseRewarded) || GearCue){
    const float Change=GearCue && RetrieveSpeed<PreviousRetrieveSpeed?Profile.Stop:Profile.Restart;
    Cue=FMath::Max(Cue,Change*(.65f+.35f*SpeedFit));
   }
   // Fish under the drowned timber ambush a stopped lure. In the open
   // mist pond pike and trout break from their patrol on a fast restart.
   if(HabitatIndex==3 && FishType==0 && (NewTwitch || Paused))Cue*=1.26f;
   if(HabitatIndex==4 && (FishType==2 || FishType==3) && (Resumed || GearCue) && RetrieveSpeed>=220.f)Cue*=1.32f;
   if(Cue>0 && Distance<650.f){
    SameCadenceSeconds=0;
    InterestLevel=FMath::Min(1.f,InterestLevel+Cue*Response);
    CommitmentSeconds=2.4f;
   }
   const bool Bored=SameCadenceSeconds>5.f || (!Moving && PauseSeconds>3.f && TwitchAge>2.4f);
   if(Moving || (!Bored && CommitmentSeconds>0)){
    const float Proximity=Distance<450.f?1.f:.35f;
    // Identical retrieval can draw a follower but cannot cross the attack gate.
    const float InterestCap=CommitmentSeconds>0?1.f:(Bored?.48f:.66f);
    if(InterestLevel<InterestCap){
     const float Build=Moving?.16f+.21f*SpeedFit:.20f;
     InterestLevel=FMath::Min(InterestCap,InterestLevel+Dt*Build*Response*Proximity);
    }else if(CommitmentSeconds<=0){
     InterestLevel=FMath::Max(InterestCap,InterestLevel-Dt*.16f);
    }
   }else{
    InterestLevel=FMath::Max(0.f,InterestLevel-Dt*(Bored?.15f:.045f));
   }
   Behavior=Bored?EFishBehavior::Hesitating:EFishBehavior::Following;
   // Running out of cover at the shallow shelf can turn a close follow
   // into a last dart. A change of cadence is still needed to commit.
   const bool AtShelf=HabitatIndex>=3 && Distance<205.f && Cove::Basin(HabitatIndex).Distance(Pos.X,Pos.Y)>-455.f;
   if(CommitmentSeconds>0 && InterestLevel>=(AtShelf?.71f:.84f)+.06f*Temperament+.06f*Wariness && Distance<310.f){
    Behavior=EFishBehavior::Attacking;
    const float SpeciesWindows[]={1.02f,1.10f,.88f,.90f};
    const float SpeciesStrengths[]={1.f,.78f,1.23f,1.04f};
    StrikeWindow=FMath::Clamp(SpeciesWindows[FishType]+.15f*Fit-.06f*Temperament,.70f,1.20f);
    BiteStrength=FMath::Clamp(SpeciesStrengths[FishType]+.22f*(SizeFactor-1.f)+.10f*(Temperament-.5f),.6f,1.4f);
   }
  }
  const FVector Approach=(Lure-Pos).GetSafeNormal();
  const FVector Side(-Approach.Y,Approach.X,0);
  if(Behavior==EFishBehavior::Attacking){
   Target=Lure;
   Speed=430.f+100.f*BiteStrength;
  }else if(Behavior==EFishBehavior::Hesitating){
   Target=Lure-Approach*190.f+Side*(FMath::Sin(Age*1.7f+Seed)*90.f);
   Speed=FMath::Max(160.f,RetrieveSpeed+25.f);
  }else{
   Target=Lure-Approach*110.f+Side*(FMath::Sin(Age*1.2f+Seed)*32.f);
   Speed=FMath::Max(Profile.ChaseSpeed+65.f*InterestLevel,RetrieveSpeed+45.f);
  }
 }else{
  InterestLevel=FMath::Max(0.f,InterestLevel-Dt*.30f);
  CommitmentSeconds=0;
  SameCadenceSeconds=0;
  Behavior=Cooldown>0?EFishBehavior::Escaping:EFishBehavior::Patrol;
  if(Cooldown>0)Speed=HabitatIndex<0 || FVector::DistSquared(Pos,Home)>FMath::Square(280.f)?190.f:35.f;
  // A lost lane or a reset rod cannot carry this cast's advantage into the next.
  if(!Attractive){RetrieveRunSeconds=0;bPauseRewarded=false;FeedingCastSeconds=0;}
 }
 if(FlightSeconds>0){
  FlightSeconds=FMath::Max(0.f,FlightSeconds-Dt);
  Target=FlightTarget;Speed=300.f;
 }else if(SurfaceForageSeconds>0 && Behavior==EFishBehavior::Patrol){
  Target=SurfaceForageTarget;
  if(HabitatIndex>=0){
   const float Turn=(6.f-SurfaceForageSeconds)*.87f;
   Target+=FVector(62.f*FMath::Sin(Turn),49.f*(1.f-FMath::Cos(Turn)),0);
  }
 }
 if(Moving)bPauseRewarded=false;
 PreviousPauseSeconds=PauseSeconds;
 PreviousRetrieveSpeed=RetrieveSpeed;
 PreviousTwitchAge=TwitchAge;
 InterestLevel=FMath::Clamp(InterestLevel,0.f,1.f);
 Curiosity=InterestLevel;
 const FVector Direction=Target-Pos;
 const FRotator PrevHeading=GetActorRotation();
 if(!Direction.IsNearlyZero()){
  const FRotator Heading=FMath::RInterpTo(PrevHeading,Direction.Rotation(),Dt,Behavior==EFishBehavior::Attacking?7.f:3.f);
  FVector Next=Pos+Direction.GetSafeNormal()*FMath::Min(static_cast<float>(Direction.Size()),Speed*Dt);
  if(HabitatIndex>=0){
   Next=Cove::Constrain(Next,HabitatIndex,HabitatIndex>=3?150.f:240.f);
   const double Upper=SurfaceForageSeconds>0?-10.0:FMath::Max(-24.0,Pos.Z-static_cast<double>(Dt*55.f));
   Next.Z=FMath::Clamp(Next.Z,static_cast<double>(Cove::Height(Next.X,Next.Y)+24.f),Upper);
  }
  SetActorLocationAndRotation(Next,Heading);
 }
 // Use actual travel after habitat constraints. A fish holding off the
 // lure should brake and steer even if its AI still permits a fast chase.
 if(!IsHidden() && (Behavior!=EFishBehavior::Patrol || Body->WasRecentlyRendered(.25f) || Tail->WasRecentlyRendered(.25f))){
  const float Step=FMath::Max(.001f,Dt);
  const float Travel=float(FVector::Dist(Pos,GetActorLocation()))/Step;
  const float Turn=float(FMath::FindDeltaAngleDegrees(PrevHeading.Yaw,GetActorRotation().Yaw))/(Step*185.f);
  const float Coast=.5f+.5f*FMath::Sin(Age*2.07f+Seed+.65f*FMath::Sin(Age*.73f));
  const float Push=FMath::Clamp(Travel/365.f,0.f,1.f);
  AdvanceStroke(Dt,Push+(.16f*Coast+.1f*FMath::Min(1.f,FMath::Abs(Turn)))*(1.f-Push),Turn);
  const float Drive=.15f+.85f*SwimEffort;
  const float Breath=.5f+.5f*FMath::Sin(Age*5.1f+Seed);
  PoseSpine(Drive,SwimBank,Breath,FRotator(
   .78f*FMath::Sin(Age*2.22f+Seed)+.32f*FMath::Sin(StrokePhase),
   3.6f*SwimBank+2.5f*Drive*FMath::Sin(StrokePhase-.4f),
   13.f*SwimBank+2.2f*Drive*FMath::Sin(StrokePhase-1.2f)));
 }
 return Behavior==EFishBehavior::Attacking && FVector::DistSquared(GetActorLocation(),Lure)<FMath::Square(65.f);
}
void ALureFish::AdvanceStroke(float Dt,float Effort,float Turn){
 // Integrating cadence keeps the phase continuous across attack and glide.
 // Small perch beat faster, long pike coast longer between sweeps.
 const float Cadence[]={1.f,1.17f,.84f,1.08f};
 const float Response=1.f-FMath::Exp(-Dt*9.f);
 SwimEffort=FMath::Lerp(SwimEffort,Effort,Response);
 SwimBank=FMath::Lerp(SwimBank,FMath::Clamp(Turn,-1.f,1.f),Response);
 const float Rate=(4.1f+16.8f*SwimEffort)*Cadence[Species]*FMath::Clamp(1.16f-.16f*SizeFactor,.8f,1.05f);
 StrokePhase=FMath::Fmod(StrokePhase+Dt*Rate,2.f*PI);
}
void ALureFish::PoseSpine(float Strength,float Bank,float Breath,const FRotator& Lean,float PivotX){
 const FVector Pivot(PivotX,0,0);
 const FQuat Rotation=Lean.Quaternion();
 Body->SetRelativeLocationAndRotation(Pivot-Rotation.RotateVector(Pivot),Rotation);
 const float FinYaw=-(bNaturalPerch?4.f:10.f)*Strength*FMath::Sin(StrokePhase-4.3f);
 Tail->SetRelativeRotation(FRotator(0,FinYaw-4.f*Bank,0));

 // Tools/apply_fish_motion.py reads these two float4s on the vertex stage.
 // Use one shared axis and phase, with signed local X mapping each part
 // onto the same spine. The two halves still meet at their authored pivot.
 const float Span=FMath::Max(1.f,float(-Tail->GetRelativeLocation().X));
 const FVector Side=Body->GetRightVector()*(Span*SizeFactor);
 float Data[]={float(Side.X),float(Side.Y),float(Side.Z),.0075f*Breath,
               StrokePhase,.13f*Strength,1.f/Span,.52f*Bank};
 Body->SetCustomPrimitiveDataFloatArray(0,TConstArrayView<float>(Data));
 Data[6]=-float(Tail->GetRelativeScale3D().X)/Span;
 Tail->SetCustomPrimitiveDataFloatArray(0,TConstArrayView<float>(Data));
}
void ALureFish::SetHooked(FVector MouthPosition,float Time){
 ShowWake(0);
 Behavior=EFishBehavior::Hooked;
 const float TowardBank=HabitatIndex>=3?0.f:180.f;
 const FRotator Heading(0,TowardBank+FMath::Sin(Time*2)*22,FMath::Sin(Time*3)*9);
 const float Snout=Body->GetStaticMesh()?Body->GetStaticMesh()->GetBoundingBox().Max.X:20.f;
 FVector Centre=MouthPosition-Heading.Vector()*Snout*SizeFactor;
 if(HabitatIndex>=3){
  Centre=Cove::Constrain(Centre,HabitatIndex,95.f);
  Centre.Z=FMath::Max(Centre.Z,double(Cove::Height(Centre.X,Centre.Y)+17.f));
 }
 SetActorLocationAndRotation(Centre,Heading);
 const float Dt=LastPoseTime<0?0.f:FMath::Clamp(Time-LastPoseTime,0.f,.12f);
 LastPoseTime=Time;
 const float Surge=.5f+.5f*FMath::Sin(Time*3.35f+Seed+.65f*FMath::Sin(Time*1.9f));
 AdvanceStroke(Dt,.48f+.52f*Surge,.52f*FMath::Cos(Time*2.f));
 // Tilt about the snout so a head shake never separates the lip from the hook.
 PoseSpine(SwimEffort,SwimBank,.5f+.5f*FMath::Sin(Time*8.1f+Seed),FRotator(
  2.6f*SwimEffort*FMath::Sin(StrokePhase+.7f),3.8f*SwimEffort*FMath::Sin(StrokePhase),
  6.f*SwimBank+3.f*FMath::Sin(StrokePhase-.9f)),Snout);
}
void ALureFish::PoseCatch(float Time,float Lift){
 const float Dt=LastPoseTime<0?0.f:FMath::Clamp(Time-LastPoseTime,0.f,.12f);
 LastPoseTime=Time;
 // Breathe steadily in the net, with an occasional short fin flick. Ease
 // back into a full stroke as the basket enters the water for release.
 const float Breath=.5f+.5f*FMath::Sin(Time*5.8f+Seed+.28f*FMath::Sin(Time*2.f));
 const float Flick=FMath::SmoothStep(.86f,.995f,FMath::Sin(Time*1.93f+Seed+.44f*FMath::Sin(Time*.89f)));
 AdvanceStroke(Dt,FMath::Lerp(.68f,.045f+.26f*Flick,Lift),0.f);
 const float Drive=FMath::Lerp(.68f,.024f+.16f*Flick,Lift);
 PoseSpine(Drive,0,Breath,FRotator(.55f*(Breath-.5f),.95f*Drive*FMath::Sin(StrokePhase),
  1.4f*(Breath-.5f)+1.25f*Flick*FMath::Sin(StrokePhase)));
}
void ALureFish::Escape(bool bReleased){
 const float Rest=RestAfterEncounter(bReleased);
 ResetEncounter();Behavior=EFishBehavior::Escaping;++EncounterCount;bLastReleased=bReleased;
 Cooldown=Rest;
 if(HabitatIndex>=0){
  Wariness=FMath::Min(1.f,Wariness+(bReleased?.8f:.55f));
  // Trophy display is above the bank: release back at the water's edge,
  // then let the fish swim home while its rest timer keeps it unavailable.
  FVector Release=Cove::Constrain(GetActorLocation(),HabitatIndex,HabitatIndex>=3?150.f:240.f);
  Release.Z=FMath::Clamp(Release.Z,static_cast<double>(Cove::Height(Release.X,Release.Y)+24.f),-24.0);
  SetActorLocation(Release);
 }
 SetActorHiddenInGame(false);
}

void ALureFish::SetSpecies(int32 Type){
 Species=Type%4;
 const TCHAR* Names[]={TEXT("Bass"),TEXT("PerchNatural"),TEXT("Pike"),TEXT("Trout")};
 bNaturalPerch=Species==1;
 const FString Folder=bNaturalPerch?TEXT("/Game/Fishing/Perch/"):TEXT("/Game/Fishing/JourneyFish/");
 auto SetPart=[&](UStaticMeshComponent* Part,const TCHAR* Suffix){
  const FString Name=FString(TEXT("SM_"))+Names[Species]+Suffix;
  if(auto* Mesh=LoadObject<UStaticMesh>(nullptr,*(Folder+Name+TEXT(".")+Name)))Part->SetStaticMesh(Mesh);
 };
 SetPart(Body,TEXT("Body"));SetPart(Tail,TEXT("Tail"));
 if(FParse::Param(FCommandLine::Get(),TEXT("LureCapture"))){
  UE_LOG(LogTemp,Display,TEXT("LURE_FISH_ASSET species=%d mesh=%s"),Species,*GetPathNameSafe(Body->GetStaticMesh()));
 }
 SizeFactor=.8f+FMath::Frac(Seed*.719f+.31f)*.55f;
 const float Base[]={1.5f,.45f,3.2f,1.15f};Weight=Base[Species]*FMath::Pow(SizeFactor,3.f);
 SetActorScale3D(FVector(SizeFactor));
 const float TailX[]={-22.5f,-15.3f,-33.75f,-21.4f};Tail->SetRelativeLocation(FVector(TailX[Species],0,0));
 // Match the authored body proportions so changing species does not retain
 // a full-size bass tail on a smaller perch or narrower pike body.
 Tail->SetRelativeScale3D(FVector::OneVector);
 if(bNaturalPerch){Tail->SetRelativeLocation(FVector(-11.829231f,0,0));Tail->SetRelativeScale3D(FVector::OneVector);}
}
float ALureFish::LengthCm() const {
 if(!Body->GetStaticMesh() || !Tail->GetStaticMesh())return 50.f*SizeFactor;
 const float Nose=Body->GetStaticMesh()->GetBoundingBox().Max.X;
 const float End=Tail->GetRelativeLocation().X+Tail->GetStaticMesh()->GetBoundingBox().Min.X*Tail->GetRelativeScale3D().X;
 return (Nose-End)*SizeFactor;
}
FString ALureFish::SpeciesName() const { const TCHAR* Names[]={TEXT("大口黑鲈"),TEXT("河鲈"),TEXT("白斑狗鱼"),TEXT("虹鳟")};return Names[Species];}
