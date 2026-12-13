#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "PondLegends.h"
#include "CoveTerrain.h"

namespace PondBalance {
constexpr int32 Layouts=8;
enum class EPlan : uint8 { Recommended, Alternate, Steady, Minnow, AfterLoss, Count };
constexpr int32 PlanCount=static_cast<int32>(EPlan::Count);

struct FResult {
 int32 Trials=0,Normal=0,Named=0,Species[4]={};
 float BiteSeconds=0;
 int32 Bites() const {return Named+Normal;}
 void Print(int32 Spot,int32 Lure,const TCHAR* Period,const TCHAR* Plan) const {
  UE_LOG(LogTemp,Display,TEXT("LURE_POND_BALANCE spot=%d lure=%d period=%s style=%s trials=%d ordinary=%d legend=%d missed=%d bass=%d perch=%d pike=%d trout=%d mean_bite_s=%.2f"),
   Spot,Lure,Period,Plan,Trials,Normal,Named,Trials-Bites(),Species[0],Species[1],Species[2],Species[3],
   Bites()>0?BiteSeconds/Bites():0.f);
 }
};

// Each track describes only a presentation in centimetres. The same fish
// selection, depth limits, response and attack rules used in play decide
// whether anything follows or bites. No interest, cooldown or attack edits.
ALureFish* Present(TArrayView<ALureFish*> Group,FVector Position,FVector Bank,int32 Bait,EPlan Plan,FResult& Result){
 ++Result.Trials;
 constexpr float Step=1.f/24.f;
 FLurePresentation P;P.LureType=Bait;
 float Pause=0,Twitch=100;
 bool WasMoving=false;
 for(int32 Frame=0;Frame<12*24;++Frame){
  const int32 ActiveFrame=Frame-(Bait==2?54:0);
  const int32 Cycle=ActiveFrame%54;
  float Speed=0;
  bool Snap=false;
  if(ActiveFrame>=0){
   if(Plan==EPlan::Steady)Speed=Bait==2?270.f:180.f;
   else if(Bait==3 && Plan!=EPlan::Alternate)Snap=ActiveFrame%22==3;
   else if(Bait==2 && Plan==EPlan::Alternate)Speed=Cycle<20?100.f:(Cycle<42?270.f:0.f);
   else if(Bait==2)Speed=Cycle<28?270.f:0.f;
   else{
    Speed=Cycle<26?(Bait==3?100.f:180.f):0.f;
    Snap=Cycle==32;
   }
  }
  Pause=Speed>0 || WasMoving?0.f:Pause+Step;
  Twitch=Snap?0.f:Twitch+Step;
  P.RetrieveSpeed=Speed;P.PauseSeconds=Pause;P.TwitchAge=Twitch;
  WasMoving=Speed>0;
  const float Pulse=FMath::Max(0.f,1.f-Twitch/.26f);
  const FVector Axis=(Bank-Position).GetSafeNormal2D();
  Position+=Axis*(Speed+Pulse*(Bait==3?375.f:205.f))*Step;
  const float Floor=Cove::Height(Position.X,Position.Y)+7.f;
  if(Floor>-8.f || FVector::DistSquared2D(Position,Bank)<FMath::Square(300.f))break;
  float Z=Position.Z;
  if(Bait==3)Z=-2.f+FMath::Sin(Frame*Step*8.f)*1.4f+Pulse*10.f;
  else if(Bait==2)Z+=Step*(Speed>0?Speed*.26f-25.f:-53.f);
  else Z=FMath::FInterpTo(Z,Speed>0?-42.f-Speed*.24f:FMath::Min(-45.f,Z),Step,2.5f)+Pulse*85.f*Step;
  Position.Z=FMath::Clamp(Z,Floor,Bait==3?10.f:-3.f);
  ALureFish* Chosen=nullptr;
  float Best=MAX_flt;
  for(auto* Candidate:Group)if(Candidate->CanRespondToLure(Position)){
   const float Score=Candidate->ResponseScore(Position,P);
   if(Score<Best){Best=Score;Chosen=Candidate;}
  }
  for(auto* Candidate:Group)if(Candidate->Simulate(Step,Position,Chosen==Candidate,P)){
   if(Candidate->LegendId>=0)++Result.Named;else ++Result.Normal;
   ++Result.Species[Candidate->Species];Result.BiteSeconds+=Frame*Step;
   return Candidate;
  }
 }
 return nullptr;
}
}

int32 ALurePawn::RunPondBalanceTest(){
 using namespace PondBalance;
 // Keep the live population (including its individual memories) untouched.
 TGuardValue<TArray<ALureFish*>> PreserveFish(Fish,TArray<ALureFish*>());
 TGuardValue<ULureSave*> PreserveSave(SaveData,nullptr);
 TGuardValue<int32> PreserveSeed(PopulationSeed,731947);
 int32 Failures=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  Failures+=!Pass;
  UE_LOG(LogTemp,Display,TEXT("LURE_POND_BALANCE %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
 };
 for(const auto& Profile:PondLegends::Fish){
  const int32 Index=Profile.Spot;
  const FVector Bank=BankLocation(Index);
  const FVector Landing=Index==3?FVector(-5960,-400,0):FVector(-5130,5200,0);
  FResult Totals[3][PlanCount]={};
  for(int32 Series=0;Series<Layouts;++Series){
   PopulationSeed=731947+Series*92821;
   EnsurePondFish(Index);
   FRandomStream Random(PopulationSeed);
   const float Angle=Random.FRandRange(0.f,2.f*PI);
   const float Spread=Series*44.f;
   const FVector Splash=Landing+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*Spread;
   for(int32 Period=0;Period<3;++Period){
    const int32 Hour=Period==0?1:(Period==1?3:Profile.Time);
    const int32 Sky=Period==2 && Index==4?2:0;
    const bool PresentNow=Profile.IsPresent(Hour,Sky);
    for(int32 Style=0;Style<static_cast<int32>(EPlan::AfterLoss);++Style){
     const auto Plan=static_cast<EPlan>(Style);
     const int32 Bait=Plan==EPlan::Minnow?0:Profile.Lure;
     for(auto* Candidate:Fish){
      Candidate->ResetEncounter();
      Candidate->RestoreMemory(FLegendMemory{});
      Candidate->SetActorLocation(Candidate->Home);
      Candidate->SetActorHiddenInGame(Candidate->LegendId>=0 && !PresentNow);
      Candidate->Activity=Hour==0 || Hour==2?1.15f:.8f;
      // Patrol phase and seed advance independently between presentations.
      for(int32 J=0;J<14+Series*3;++J)Candidate->Simulate(.2f,Splash,false,FLurePresentation());
     }
     auto* Taken=Present(Fish,Splash,Bank,Bait,Plan,Totals[Period][Style]);
     if(Taken && Taken->LegendId>=0 && Plan==EPlan::Recommended){
      Taken->Escape(false);Taken->RememberBait(Bait);
      Present(Fish,Splash,Bank,Bait,EPlan::AfterLoss,Totals[Period][static_cast<int32>(EPlan::AfterLoss)]);
     }
    }
   }
   for(auto* Candidate:Fish)Candidate->Destroy();
   Fish.Reset();
  }
  const TCHAR* PeriodLabels[]={TEXT("afternoon"),TEXT("night"),Index==3?TEXT("dusk"):TEXT("foggy-morning")};
  const TCHAR* Styles[]={TEXT("recommended"),TEXT("alternate"),TEXT("steady"),TEXT("minnow"),TEXT("after-loss")};
  for(int32 Period=0;Period<3;++Period){
   auto& Row=Totals[Period];
   for(int32 Style=0;Style<PlanCount;++Style)if(Row[Style].Trials)
    Row[Style].Print(Index,Style==static_cast<int32>(EPlan::Minnow)?0:Profile.Lure,PeriodLabels[Period],Styles[Style]);
   const FResult& Main=Row[static_cast<int32>(EPlan::Recommended)];
   const FResult& Alternate=Row[static_cast<int32>(EPlan::Alternate)];
   const FResult& Steady=Row[static_cast<int32>(EPlan::Steady)];
   const FResult& Minnow=Row[static_cast<int32>(EPlan::Minnow)];
   const FResult& Rest=Row[static_cast<int32>(EPlan::AfterLoss)];
   Check(Steady.Bites()==0,TEXT("constant winding alone cannot force a bite"));
   if(Period<2){
    Check(Main.Named+Alternate.Named+Minnow.Named==0,TEXT("no named fish outside its feeding window"));
    Check(Main.Normal>=Layouts/2 && Alternate.Normal>=Layouts/2,
     TEXT("both active retrieves find regular residents across changing layouts"));
   }else{
    Check(Main.Named>=Layouts/2 && Main.Normal>0,
     TEXT("the preferred presentation targets a named fish but nearby residents can win"));
    Check(Minnow.Normal>=Layouts/2 && Rest.Normal*2>=Rest.Trials && Rest.Trials>0 && Rest.Named==0,
     TEXT("switching bait or losing the named fish leaves other residents available"));
   }
  }
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_POND_BALANCE COMPLETE failures=%d"),Failures);
 return Failures;
}
