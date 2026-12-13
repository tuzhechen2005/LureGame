#include "LureFeeding.h"
#include "LureWorld.h"
#include "FishingVisuals.h"
#include "LureSave.h"
#include "LureBitePlan.h"
#include "CoveTerrain.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"

namespace {
FVector PastRise(const FVector& Bank,FVector Rise){
 Rise.Z=0;
 return Rise+(Rise-Bank).GetSafeNormal2D()*210.f;
}
}

FVector ALurePawn::FeedingTarget() const {
 return PastRise(GetActorLocation(),Feeding.Position);
}

bool ALurePawn::FeedingActive() const {
 if(Feeding.Spot!=Spot || Clock>=Feeding.Until || OnTour() || Tracking || !AtBank() ||
    (Phase!=EFishingPhase::Ready && Phase!=EFishingPhase::Charging && Phase!=EFishingPhase::Flying))return false;
 const auto* F=Feeding.Resident.Get();
 if(!F || F->IsHidden() || F->Cooldown>0 || F->Behavior!=EFishBehavior::Patrol)return false;
 const FVector Goal=FeedingTarget();
 return CanLandAt(Goal) && FVector::Dist2D(Goal,TargetWater())>TargetRadius+FLureFeeding::Radius;
}

float ALurePawn::FeedingQuality(FVector Landing) const {
 if(!FeedingActive() || !CanLandAt(Landing))return 0.f;
 return FMath::Max(0.f,1.f-float(FVector::Dist2D(FeedingTarget(),Landing))/FLureFeeding::Radius);
}

FString ALurePawn::FeedingHint() const {
 const double Angle=FMath::FindDeltaAngleDegrees(GetControlRotation().Yaw,(Feeding.Position-GetActorLocation()).Rotation().Yaw);
 const TCHAR* Side=FMath::Abs(Angle)<8.?TEXT("前方"):Angle<0?TEXT("左侧"):TEXT("右侧");
 const TCHAR* Tactics[]={TEXT("米诺抽停"),TEXT("软虫慢收"),TEXT("亮片快收"),TEXT("亮片变速")};
 return FString::Printf(TEXT("%s水花  /  %s  /  抛远 2 米带过"),Side,Tactics[FMath::Clamp(Feeding.Species,0,3)]);
}

void ALurePawn::UpdateFeeding(){
 auto* Resident=Feeding.Resident.Get();
 if(Phase==EFishingPhase::Retrieving && Resident && Feeding.bHit && Feeding.Spot==Spot && !OnTour())
  Resident->FollowFeedingCast(Feeding.Position);
 if((Phase!=EFishingPhase::Ready && Phase!=EFishingPhase::Charging && Phase!=EFishingPhase::Flying) ||
    OnTour() || Tracking || bObserve || !AtBank()){
  Feeding.Resident.Reset();Feeding.Until=0;
  return;
 }
 if(Feeding.Spot!=Spot && Resident){
  Feeding.Resident.Reset();Feeding.Until=0;
  Resident=nullptr;
 }

 // Signal only after the fish itself arrives at the surface. Keep the cast
 // target fixed once exposed, even when the swimmer turns or dives again.
 if(Resident && Resident->IsSurfaceForaging() && !Resident->IsHidden() &&
    Resident->GetActorLocation().Z>-20 && Clock>=Feeding.NextSplash &&
    (Phase==EFishingPhase::Ready || Phase==EFishingPhase::Charging)){
  const FVector Here=Resident->GetActorLocation();
  Feeding.NextSplash=Clock+2.55f;
  if(Resident->LegendId>=0){
   // A trophy's existing rise remains a clue, never a precision target.
   SurfaceCue(Here,.53f);
  }else{
   if(Feeding.Until==0.f){
    Feeding.Position=FVector(Here.X,Here.Y,0);
    Feeding.Until=Clock+13.f;
   }
   if(FeedingActive()){
    SurfaceCue(Here,.72f);
    if(Clock-ShoalTime>=7.f){
     ShoalOrigin=Cove::Constrain(Here,Spot,195.f);ShoalOrigin.Z=0;
     ShoalHeading=Resident->GetActorRotation().Yaw;ShoalTime=Clock;
     UpdateBaitfish();
    }
   }
  }
 }
 if(Phase!=EFishingPhase::Ready || Clock<NextHabitatCue || Clock<Feeding.Until)return;
 const FVector Bank=GetActorLocation();
 const FVector Target=TargetWater();
 FRandomStream Random(PopulationSeed^(Feeding.Sequence*7919+Spot*139));
 int32 Pick=INDEX_NONE,Named=INDEX_NONE;
 float Best=-1.f;
 for(int32 I=0;I<Fish.Num();++I){
  auto* F=Fish[I];
  if(!IsValid(F) || F->IsHidden() || F->HabitatIndex<0 || F->Cooldown>0 || F->IsSurfaceForaging() ||
     F->Behavior!=EFishBehavior::Patrol || F->Home.Z<-145.f)continue;
  if(F->HabitatIndex!=Spot && (Spot>=3 || F->HabitatIndex>=3))continue;
  const FVector P=F->GetActorLocation();
  const float Range=FVector::Dist2D(P,Bank);
  if(P.Z<-130 || Range>3220.f || Range<970.f)continue;
  if(F->LegendId>=0){Named=I;continue;}
  const FVector Goal=PastRise(Bank,P);
  if(!CanLandAt(Goal) || FVector::Dist2D(Goal,Target)<TargetRadius+FLureFeeding::Radius+85.f)continue;
  // Prefer the current reach, with nearby options across the unbroken
  // main lake. The last swimmer goes to the back of the queue.
  const float Score=Random.FRand()+(F->HabitatIndex==Spot?1.f:0.f)+(Feeding.Previous!=I?2.f:0.f);
  if(Score>Best){Best=Score;Pick=I;}
 }
 if(Named!=INDEX_NONE && (Pick==INDEX_NONE || Feeding.Sequence%3==2))Pick=Named;
 if(Pick==INDEX_NONE || !Fish[Pick]->BeginSurfaceForage()){
  NextHabitatCue=Clock+2.f;
  return;
 }
 Feeding.Spot=Spot;Feeding.Resident=Fish[Pick];Feeding.Species=Fish[Pick]->Species;
 Feeding.Until=0;Feeding.NextSplash=Clock;Feeding.Previous=Pick;++Feeding.Sequence;
 // Only pace the next ordinary rise. The first cast, the 13-second
 // precision window and the separate trophy cue keep their original timing.
 const float Activity=BitePlan::ActivityAt(Spot,TimeOfDay,Weather,SaveData?SaveData->FishingDayIndex:0);
 NextHabitatCue=Clock+(Pick==Named?8.f:18.f/Activity)+Random.FRandRange(0.f,3.f);
}

int32 ALurePawn::RunFeedingTest(){
 // Isolate the five casts from fish cooldowns, equipment and the tour save
 // left by earlier trail tests. Use real sim steps and the actual cast path.
 auto* PC=Cast<APlayerController>(GetController());
 if(!PC)return 1;
 int32 Errors=0;
 auto Check=[&](bool Pass,const TCHAR* Description){
  Errors+=!Pass;
  UE_LOG(LogTemp,Display,TEXT("LURE_FEEDING_TEST %s: spot=%d %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Spot,Description);
 };
 TGuardValue<ULureSave*> SaveGuard(SaveData,NewObject<ULureSave>());
 TGuardValue<TArray<ALureFish*>> FishGuard(Fish,TArray<ALureFish*>());
 TGuardValue<ALureFish*> CatchGuard(ActiveFish,nullptr);
 SaveData->DiscoveredPonds=3;
 PopulateLake();
 bMenuOpen=false;bObserve=false;TimeOfDay=1;Weather=0;
 constexpr float Step=1.f/30.f;
 auto Advance=[&](){
  Clock+=Step;PhaseTime+=Step;
  if(Phase==EFishingPhase::Flying || Phase==EFishingPhase::Retrieving)UpdateLure(Step);
  UpdateFish(Step);UpdateShoreCues(Step);
 };
 for(int32 Index=0;Index<5;++Index){
  ResetCast();TravelTo(Index);ShoalTime=Clock-10;
  Check(!FeedingActive() && !Feeding.bHit,TEXT("travel clears the last rise and cast result"));
  for(int32 Frame=0;Frame<1200 && !FeedingActive();++Frame)Advance();
  auto* Resident=Feeding.Resident.Get();
  Check(FeedingActive() && Resident && Resident->IsSurfaceForaging() && Resident->LegendId<0 &&
    Resident->GetActorLocation().Z>-20 && Resident->WakeVisible() &&
    FVector::Dist2D(CuePosition,Resident->GetActorLocation())<1.,
    TEXT("a real shallow patrol leaves a visible wake at the surface break"));
  if(!Resident || !FeedingActive())continue;
  const FVector Goal=FeedingTarget();
  Check(FeedingQuality(Goal)>.99f && FeedingQuality(TargetWater())==0 &&
    FVector::Dist2D(Goal,TargetWater())>TargetRadius+FLureFeeding::Radius,
    TEXT("the feeding lane and regular casting circle do not overlap"));
  {
   TGuardValue<int32> Tour(SaveData->TourCastsLeft,9);
   Check(!FeedingActive() && FeedingQuality(Goal)==0,TEXT("tour rejects feeding bonuses"));
  }
  {
   TGuardValue<float> Later(Clock,Feeding.Until+.01f);
   Check(FeedingQuality(Goal)==0,TEXT("a faded surface break awards no precision"));
  }
  for(int32 Frame=0;Frame<6;++Frame)Advance();
  Check(Baitfish.Num()==4 && Baitfish[0]->IsVisible() && Baitfish[0]->GetComponentLocation().Z>0,
    TEXT("a bounded shoal scatters before the cast"));
  PC->SetControlRotation(FRotator(-7,(Goal-GetActorLocation()).Rotation().Yaw,0));
  float Low=0,High=0;
  const bool Reachable=AimBandAt(Goal,FLureFeeding::Radius,Low,High);
  Check(Reachable,TEXT("the lure can reach the moving patrol from this bank"));
  if(!Reachable)continue;
  PressCast();Charge=(Low+High)*.5f;
  Check(FeedingQuality(PredictCast(Charge).Landing())>.5f,TEXT("charging preserves an accurate predicted landing"));
  ReleaseCast();
  for(int32 Frame=0;Frame<120 && Phase==EFishingPhase::Flying;++Frame)Advance();
  Check(Phase==EFishingPhase::Retrieving && Feeding.bHit && LastCastQuality>.5f &&
    !FeedingActive() && !ActiveFish,TEXT("real splash earns precision without scheduling a bite"));
  for(int32 Frame=0;Frame<24;++Frame)Advance();
  Check(Phase==EFishingPhase::Retrieving && !ActiveFish,TEXT("a still lure does not force a bite"));
 }
 ResetCast();
 for(auto* F:Fish)if(IsValid(F))F->Destroy();
 UE_LOG(LogTemp,Display,TEXT("LURE_FEEDING_TEST COMPLETE failures=%d"),Errors);
 return Errors;
}
