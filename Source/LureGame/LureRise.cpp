#include "LureWorld.h"
#include "LureSave.h"
#include "FishingVisuals.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

float ALurePawn::PumpLift() const{
 if(Phase!=EFishingPhase::Fighting || Fight.PumpRemaining<=0)return 0;
 const float U=1.f-Fight.PumpRemaining/FFishingFight::PumpDuration;
 return FMath::SmoothStep(0.f,.26f,U)*(1.f-FMath::SmoothStep(.26f,1.f,U));
}

int32 ALurePawn::RunRiseTest(){
 int32 Errors=0;
 auto Check=[&](bool Good,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_RISE_TEST %s: %s"),Good?TEXT("PASS"):TEXT("FAIL"),Label);
  Errors+=!Good;
 };
 TGuardValue<ULureSave*> Session(SaveData,NewObject<ULureSave>());
 TGuardValue<ALureFish*> Resident(ActiveFish,Fish.Num()?Fish[0]:nullptr);
 if(!IsValid(ActiveFish)){Check(false,TEXT("live fish fixture"));return Errors;}
 SaveData->CompletedNotes=63;SaveData->WorkshopPoints=0;
 SaveData->DiscoveredPonds=3;Spot=0;Catches=0;LureType=0;
 Fight=FFishingFight();Fight.Time=20;Fight.CleanSeconds=16;HookQuality=.91f;LastCastQuality=1;
 auto Catch=[&](bool Hit,int32 Pumps){
  Feeding.bHit=Hit;Feeding.Spot=Spot;Fight.PumpCount=Pumps;
  ++Catches;RecordCatch();
 };
 Catch(false,0);
 const int32 Base=CatchScore;
 Catch(false,5);
 Check(SaveData->RiseMarks==0 && CatchScore==Base+60,TEXT("pump score capped at three and cannot earn a solo mark"));
 Catch(true,0);
 Check(!bNewRiseMark && SaveData->RiseMarks==0 && CatchScore==Base,TEXT("surface cast alone does not complete the challenge"));
 for(Spot=0;Spot<5;++Spot){
  const int32 Balance=SaveData->WorkshopPoints;
  Catch(true,1);
  const int32 Normal=2+int32(bTrophy);
  Check(bNewRiseMark && SaveData->RiseMarks==(2<<Spot)-1 &&
        CatchScore==Base+20 && SaveData->WorkshopPoints==Balance+Normal+3,TEXT("same cast completes the bank and awards three extra workshop points"));
  Catch(true,2);
  Check(!bNewRiseMark && SaveData->WorkshopPoints==Balance+2*Normal+3,TEXT("repeat catch pays only normal workshop points"));
 }
 Spot=0;
 for(int32 I=0;I<102;++I)Catch(false,0);
 TArray<uint8> Data;
 const auto* Read=UGameplayStatics::SaveGameToMemory(SaveData,Data)?Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Data)):nullptr;
 Check(Read && Read->RiseMarks==31 && Read->Journal.Num()==100 && !Read->Journal.Last().bFeedingCast,
       TEXT("five marks survive journal eviction and save reload"));
 SaveData->RiseMarks=0;SaveData->TourCastsLeft=1;SaveData->TourScores.Init(0,3);
 Catch(true,3);
 Check(!SaveData->RiseMarks && CatchScore==Base && SaveData->TourScores[0]==Base,
       TEXT("tour uses legacy score and rejects extra bank credit"));
 SaveData->TourCastsLeft=-1;
 Catch(true,1);
 Data.Reset();
 const auto* Book=UGameplayStatics::SaveGameToMemory(SaveData,Data)?Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Data)):nullptr;
 Check(Book && !Book->Journal.IsEmpty() && Book->Journal[0].bFeedingCast && Book->Journal[0].PumpCount==1,
       TEXT("the journal retains both techniques"));
 bMenuOpen=true;SaveData->Quality=AppliedQuality;
 const int32 Original=AppliedQuality;
 MenuAction(TEXT("quality"));UpdateGraphics(.2f);
 Check(GraphicsDelay>0 && AppliedQuality==Original,TEXT("rapid graphics clicks are deferred"));
 MenuAction(TEXT("quality"));MenuAction(TEXT("quality"));UpdateGraphics(.5f);
 Check(GraphicsDelay==0 && AppliedQuality==Original,TEXT("cycling back to original quality cancels a rebuild"));
 MenuAction(TEXT("quality"));MenuAction(TEXT("play"));
 Check(GraphicsDelay==0 && AppliedQuality==SaveData->Quality,TEXT("resuming early applies the selected quality"));
 UE_LOG(LogTemp,Display,TEXT("LURE_RISE_TEST COMPLETE failures=%d"),Errors);
 return Errors;
}

// Drive the shipped free-fishing loop. This script aims at a visible rise,
// uses normal reel and strike inputs, and never assigns a fish or bite.
void ALurePawn::RunRiseCapture(float Dt){
 static float Age=0,Waiting=0,Hold=0;
 static bool Launched=false;
 static TSet<FString> Frames;
 Age+=Dt;
 auto Shot=[&](const TCHAR* Name){
  if(Frames.Contains(Name))return;
  if(!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))){
   if(FScreenshotRequest::IsScreenshotRequested())return;
   const FString File=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Rise")/(FString(Name)+TEXT(".png")));
   FScreenshotRequest::RequestScreenshot(File,true,false);
  }
  Frames.Add(Name);
  UE_LOG(LogTemp,Display,TEXT("RISE_FRAME %s game=%.2f"),Name,Age);
 };
 if(Age>95.f || (Launched && Phase==EFishingPhase::Ready)){
  UE_LOG(LogTemp,Error,TEXT("RISE_CAPTURE FAIL phase=%d pumps=%d hit=%d shots=%d"),int32(Phase),Fight.PumpCount,Feeding.bHit,Frames.Num());
  FPlatformMisc::RequestExitWithStatus(false,1);return;
 }
 if(Age<=Dt){
  MenuAction(TEXT("play"));TravelTo(0);Pad.bSimulated=true;PadActive(true);
 }
 if(Phase==EFishingPhase::Ready && FeedingActive()){
  const FVector Target=FeedingTarget();
  GetController()->SetControlRotation(FRotator(-7,(Target-GetActorLocation()).Rotation().Yaw,0));
  Waiting+=Dt;
  if(Waiting>.35f)Shot(TEXT("Water"));
  if(Waiting>1.55f){
   const int32 Bait=Feeding.Species==0?0:Feeding.Species==1?1:2;
   EquipLure(Bait);RetrieveGear=Bait==1?0:Bait==0?1:2;
   UE_LOG(LogTemp,Display,TEXT("RISE_AIM species=%d target=%s"),Feeding.Species,*Target.ToString());
   PressCast();
  }
 }else if(Phase==EFishingPhase::Charging){
  if(FeedingQuality(PredictCast(Charge).Landing())>.60f)Shot(TEXT("Aim"));
  float Low=0,High=0;
  if(AimBandAt(FeedingTarget(),FLureFeeding::Radius,Low,High) && Charge>=(Low+High)*.5f){
   ReleaseCast();Launched=true;
  }
 }else if(Phase==EFishingPhase::Retrieving){
  if(PhaseTime>.45f)Shot(TEXT("Splash"));
  const float T=PhaseTime-(LureType==2?1.75f:LureType==1?1.18f:.18f);
  if(T>=0 && FMath::Fmod(T,2.f)<1.12f)ReelStart();else ReelStop();
  if(T>=0 && FMath::Fmod(T,2.f)>=1.12f && TwitchAge()>1.8f)Strike();
 }else if(Phase==EFishingPhase::Bite){
  if(BiteProgress()>=.43f)Strike();
 }else if(Phase==EFishingPhase::Fighting){
  if(Fight.Move==EFightMove::Recover)ReelStart();else ReelStop();
  const float Pitch=Fight.Move==EFightMove::Dive?25.f:Fight.Move==EFightMove::Jump?-25.f:0.f;
  const float Side=Fight.Move==EFightMove::HeadShake?1.f:Fight.RequiredSide();
  Pad.Move=FVector2D(Side,Pitch/25.f);
  if(Fight.CanPump() && Reeling){
   Shot(TEXT("Window"));
   if(Fight.MoveTime>Fight.PumpOpenTime()+.3f)Strike();
  }
  if(Fight.PumpRemaining>.1f && PumpLift()>.8f)Shot(TEXT("Lift"));
 }else if(Phase==EFishingPhase::Landing && PhaseTime>.46f)Strike();
 else if(Phase==EFishingPhase::Landed){
  Hold+=Dt;
  if(Hold>.95f)Shot(TEXT("Catch"));
  if(Hold>2.f && !bMenuOpen)OpenJournal();
  if(Hold>2.6f)Shot(TEXT("Book"));
  if(Hold>3.6f){
   const bool Ok=bNewRiseMark && SaveData->RiseMarks==1 && Catches==1 && Frames.Num()==7;
   UE_LOG(LogTemp,Display,TEXT("RISE_CAPTURE %s catches=%d pumps=%d marks=%d frames=%d"),Ok?TEXT("PASS"):TEXT("FAIL"),Catches,Fight.PumpCount,SaveData->RiseMarks,Frames.Num());
   FPlatformMisc::RequestExitWithStatus(false,Ok?0:1);
  }
 }
}
