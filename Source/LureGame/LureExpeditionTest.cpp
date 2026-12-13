#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "PondLegends.h"
#include "CoveTerrain.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"

void ALurePawn::RunExpeditionTest(){
 int32 Failures=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_EXPEDITION %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
  Failures+=!Pass;
 };
 auto* PC=Cast<APlayerController>(GetController());
 Check(PC && SaveData && !OnTour(),TEXT("live controls and a fresh free-fishing session"));
 if(PC && SaveData){
  // Discovery is covered by the walking test. From here on, use the
  // destination menu, public spot advice and real cast and reel actions.
  SaveData->DiscoveredPonds|=3;
  MenuAction(TEXT("play"));
  for(int32 Id=0;Id<UE_ARRAY_COUNT(PondLegends::Fish);++Id){
   const auto& Legend=PondLegends::Fish[Id];
   const int32 FPS=Id==0?60:30;
   const int32 Bit=1<<Id;
   const float Dt=1.f/FPS;
   auto Step=[&](int32 Frames){for(int32 I=0;I<Frames;++I)Tick(Dt);};
   const int32 PreviousCatches=Catches;
   MenuAction(Id==0?TEXT("spot3"):TEXT("spot4"));
   for(int32 I=0;I<4 && TimeOfDay!=Legend.Time;++I)MenuAction(TEXT("time"));
   for(int32 I=0;I<4 && Legend.Weather>=0 && Weather!=Legend.Weather;++I)MenuAction(TEXT("weather"));
   Check(Spot==Legend.Spot && AtBank() && Legend.IsPresent(TimeOfDay,Weather) && LureType==Legend.Lure,
         TEXT("the destination supplies the recommended lure and a valid fishing station"));
   if(Id==0){
    Check(TackleStats().Resistance==1 && TackleStats().Launch==1,TEXT("the king is attempted with the starter outfit"));
   }else{
    // Spend only the points actually won on the first catch. Use the
    // abrasion-resistant line with its shorter casting range for the pike.
    const int32 Points=SaveData->WorkshopPoints;
    OpenWorkshop();
    WorkshopAction(FWorkshopMenu::Down);WorkshopAction(FWorkshopMenu::Down);
    WorkshopAction(FWorkshopMenu::Left);WorkshopAction(FWorkshopMenu::Upgrade);
    WorkshopAction(FWorkshopMenu::Apply);OpenWorkshop();
    Check(!bMenuOpen && Points>SaveData->WorkshopPoints && TackleStats().Resistance>1 && TackleStats().Launch<1,
          TEXT("the first catch pays for a new line and its casting trade-off"));
   }
   AlignCast();
   float Low=0,High=0;
   const bool Aim=AimBand(Low,High) && Low<High;
   Check(Aim,TEXT("the marked water is reachable from the eastern bank"));
   if(!Aim)continue;
   PressCast();Step(FMath::RoundToInt(.75f*FPS*(Low+High)));
   const FVector Predicted=PredictCast(Charge).Landing();
   ReleaseCast();
   for(int32 Frame=0;Frame<5*FPS && Phase==EFishingPhase::Flying;++Frame)Tick(Dt);
   Check(Phase==EFishingPhase::Retrieving && Predicted.Equals(LurePosition,.1) && LastCastQuality>.7f,
         TEXT("charging into the aim band lands in water at the predicted point"));
   bool SawPursuit=false;
   const int32 Sink=FMath::RoundToInt(2.27f*FPS);
   for(int32 Frame=0;Frame<15*FPS && Phase==EFishingPhase::Retrieving;++Frame){
    if(Id==0){
     if(Frame%FPS==1)Strike();
    }else if(Frame>=Sink){
     if((Frame-Sink)%(2*FPS)<FMath::RoundToInt(1.17f*FPS))ReelStart();
     else ReelStop();
    }
    Tick(Dt);
    for(const auto* Resident:Fish)
     if(IsValid(Resident) && Resident->LegendId==Id && Resident->Behavior==EFishBehavior::Following)SawPursuit=true;
   }
   const bool Natural=Phase==EFishingPhase::Bite && ActiveFish && ActiveFish->LegendId==Id;
   UE_LOG(LogTemp,Display,TEXT("LURE_EXPEDITION spot=%d fps=%d seed=%d bite=%d baitDepth=%.2f position=%s"),
          Spot,FPS,PopulationSeed,ActiveFish?ActiveFish->LegendId:-1,Depth,*LurePosition.ToString());
   Check(Natural && SawPursuit && (SaveData->LegendsSeen&Bit),TEXT("a natural pursuit and bite identify the legend among the residents"));
   if(!Natural){ResetCast();continue;}
   auto* Caught=ActiveFish;
   Step(FMath::RoundToInt(.43f*BiteWindow*FPS));Strike();
   Check(Phase==EFishingPhase::Fighting && HookQuality>.9f && Fight.Tackle.Resistance==TackleStats().Resistance,
         TEXT("the second tug produces a strong hook with the equipped line"));
   int32 Bursts=0;
   bool Countered=false,FinalCue=false,InWater=true,TurnedFinal=false;
   for(int32 Frame=0;Frame<100*FPS && Phase==EFishingPhase::Fighting;++Frame){
    // Allow reaction time, then turn against the telegraphed move and
    // adjust drag with the normal wheel step rather than fixing tension.
    if(Fight.MoveTime>=.3f){
     if(Fight.Move==EFightMove::Recover)ReelStart();else ReelStop();
     const float Goal=Fight.IsSurging()?.40f:.55f;
     if(Drag>Goal+.02f)DragDown();else if(Drag<Goal-.02f)DragUp();
     const float Lift=Fight.Move==EFightMove::Dive?20.f:Fight.Move==EFightMove::Jump?-20.f:0.f;
     const float Side=Fight.Move==EFightMove::HeadShake?1.f:Fight.RequiredSide();
     PC->SetControlRotation(FRotator(HookFacingPitch+Lift,HookFacingYaw+Side*25.f,0));
    }
    const bool Previous=Fight.bFinalBurst;
    Tick(Dt);
    if(Fight.bFinalBurst && !Previous)++Bursts;
    if(Fight.bFinalBurst && EventLife>0 && EventTitle.Contains(TEXT("最后一搏")))FinalCue=true;
    if(!Fight.IsTelegraphing() && Fight.bCountering && Fight.Control>.5f){
     Countered|=Fight.RequiredSide()*RodSideInput>.3f;
     TurnedFinal|=Fight.bFinalBurst;
    }
    InWater&=Cove::Basin(Spot).Distance(LurePosition.X,LurePosition.Y)<0 &&
      FMath::IsNearlyEqual(Fight.Distance,DistanceMetres(),.01f);
   }
   Check(Countered && TurnedFinal && Bursts==1 && FinalCue,TEXT("a successful counter and one announced final burst precede netting"));
   Check(InWater && Phase==EFishingPhase::Landing && LurePosition.Z<0 &&
      LurePosition.Z>Cove::Height(LurePosition.X,LurePosition.Y) && DistanceMetres()<=Fight.NetDistance &&
      PreviousCatches==Catches,TEXT("the net reaches submerged water on this bank before any catch credit"));
   if(Phase!=EFishingPhase::Landing){ResetCast();continue;}
   Step(FPS/2);Strike();
   const bool Landed=Phase==EFishingPhase::Landed && ActiveFish==Caught && Catches==PreviousCatches+1;
   Check(Landed && (SaveData->LegendsCaught&Bit) && !SaveData->Journal.IsEmpty() &&
     SaveData->Journal[0].LegendId==Id && SaveData->Journal[0].bTrophy &&
     SaveData->Journal[0].SpotId==Spot && SaveData->Journal[0].Weight==Legend.Weight &&
     SaveData->Journal[0].Score==CatchScore && CatchXP>0,TEXT("manual netting earns a single trophy record and experience"));
   if(!Landed){ResetCast();continue;}
   UE_LOG(LogTemp,Display,TEXT("LURE_EXPEDITION landed id=%d kg=%.2f control=%.2f fight=%.1f net=%.2f line=%.2f score=%d"),
     Id,Caught->Weight,Fight.CleanSeconds/Fight.Time,Fight.Time,DistanceMetres(),Fight.LineCondition,CatchScore);
   Step(2*FPS);ReleaseOrResetCast();
   for(int32 Frame=0;Frame<3*FPS && Phase==EFishingPhase::Releasing;++Frame)Tick(Dt);
   const FVector Released=Caught->GetActorLocation();
   Check(Phase==EFishingPhase::Ready && !ActiveFish && Caught->bLastReleased && Caught->Cooldown>=55 &&
     Released.Z<0 && Released.Z>Cove::Height(Released.X,Released.Y) && Catches==PreviousCatches+1,
     TEXT("the same resident returns alive to its pond without a duplicate reward"));
  }
  TArray<uint8> Bytes;
  auto* Reloaded=UGameplayStatics::SaveGameToMemory(SaveData,Bytes)?
   Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
  Check(Reloaded && Reloaded->Journal.Num()==2 && Reloaded->TotalCatches==2 &&
    (Reloaded->LegendsSeen&3)==3 && (Reloaded->LegendsCaught&3)==3 && !Reloaded->LegendsEscaped &&
    Reloaded->Journal[0].LegendId==1 && Reloaded->Journal[1].LegendId==0 &&
    Reloaded->EquippedLine==2 && Reloaded->WorkshopPoints==SaveData->WorkshopPoints,
    TEXT("both real catches, line selection and remaining points survive serialization"));
 }
 UE_LOG(LogTemp,Display,TEXT("LURE_EXPEDITION COMPLETE failures=%d"),Failures);
 FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
}
