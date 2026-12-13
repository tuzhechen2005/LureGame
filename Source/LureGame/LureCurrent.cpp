#include "LureWorld.h"
#include "LureBitePlan.h"
#include "LureSave.h"
#include "PondLegends.h"
#include "FishingVisuals.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

bool ALurePawn::GiantWeather() const {
 return !OnTour() && PondLegends::Giant.IsPresent(TimeOfDay,Weather);
}

FString ALurePawn::GiantHint() const {
 const int32 Flag=1<<PondLegends::GiantId;
 const TCHAR* Status=SaveData->LegendsCaught&Flag?TEXT("已入册"):
   SaveData->LegendsEscaped&Flag?TEXT("曾脱钩"):SaveData->LegendsSeen&Flag?TEXT("已目击"):TEXT("未目击");
 return FString::Printf(TEXT("岩石岬角  /  雨夜 · 夜巡者  /  亮片沉约 2 秒  /  %s"),Status);
}

FString ALurePawn::WaterReport(int32 Index) const {
 if(GiantWeather() && Index==PondLegends::Giant.Spot){
  if(IsValid(LakeGiant) && LakeGiant->Cooldown>0)
   return FString::Printf(TEXT("巨物休息 · %d 秒"),FMath::CeilToInt(LakeGiant->Cooldown));
  return TEXT("巨物 · 亮片快收");
 }
 return BitePlan::At(Index,TimeOfDay,Weather,SaveData?SaveData->FishingDayIndex:0).Hint;
}

FString ALurePawn::FishBrief() const {
 if(GiantWeather()){
  if(!IsValid(LakeGiant) || LakeGiant->Cooldown<=0)
   return Spot==2 && AtBank()?TEXT("夜巡者   /   28 m · 亮片沉 2 秒"):TEXT("岩石岬角  /  夜巡者出没");
  return TEXT("岩石岬角  /  ")+WaterReport(2);
 }
 const int32 Day=SaveData?SaveData->FishingDayIndex:0;
 const int32 Hot=BitePlan::BestSpot(TimeOfDay,Weather,Day);
 if(BitePlan::ActivityAt(Hot,TimeOfDay,Weather,Day)<=1.f)
  return TEXT("鱼讯日历  /  设置中开启");
 if(!Discovered(Hot))return Hot==3?TEXT("橙色林道深处有鱼群"):TEXT("蓝色林道深处有鱼群");
 return TEXT("鱼群活跃  /  ")+SpotLabel(Hot);
}

void ALurePawn::UpdateGiant(){
 if(!SaveData)return;
 const bool Here=GiantWeather() && Spot==PondLegends::Giant.Spot;
 if(!IsValid(LakeGiant)){
  const auto* Memory=SaveData->LegendMemory.Find(PondLegends::GiantId);
  // Spawn only once per career session, at its actual station. A remembered
  // fish continues to recover in simulation time while the player is away.
  if(!Here && !Memory)return;
  const auto& Profile=PondLegends::Giant;
  LakeGiant=GetWorld()->SpawnActor<ALureFish>();
  if(!LakeGiant)return;
  LakeGiant->Initialize(Profile.Home,19.3f);
  LakeGiant->SetSpecies(Profile.Species);
  LakeGiant->ConfigureHabitat(Profile.Spot,1100.f,2050.f);
  LakeGiant->MarkLegend(PondLegends::GiantId);
  if(Memory)LakeGiant->RestoreMemory(*Memory);
  Fish.Add(LakeGiant);
 }
 if(LakeGiant==ActiveFish)return;
 if(LakeGiant->IsHidden()==Here)LakeGiant->SetActorHiddenInGame(!Here);
 if(!Here || LakeGiant->Cooldown>0 || Phase!=EFishingPhase::Ready || bObserve ||
    !AtBank() || Tracking || Clock<GiantPulseAt || LakeGiant->Behavior!=EFishBehavior::Patrol)return;
 // A passing bow wave is a clue to its patrol, never an automatic strike.
 if(LakeGiant->BeginSurfaceForage()){
  SurfaceCue(LakeGiant->GetActorLocation(),.96f);
  GiantPulseAt=Clock+14.f;
 }
}

int32 ALurePawn::RunCurrentTest(){
 int32 Errors=0;
 auto Check=[&](bool Ok,const TCHAR* What){
  if(Ok){UE_LOG(LogTemp,Display,TEXT("LURE_CURRENT_TEST PASS: %s"),What);}
  else{UE_LOG(LogTemp,Error,TEXT("LURE_CURRENT_TEST FAIL: %s"),What);++Errors;}
 };
 if(ActiveFish || Phase!=EFishingPhase::Ready)ResetCast();
 SaveData=NewObject<ULureSave>(this);SaveData->WorkshopPoints=0;
 SaveData->CompletedNotes=63;SaveData->DiscoveredPonds=3;
 MenuAction(TEXT("play"));TravelTo(2);
 TimeOfDay=3;Weather=1;UpdateFishWater();
 Check(!GiantWeather() && (!IsValid(LakeGiant) || LakeGiant->IsHidden()),TEXT("a dry night leaves ordinary lake fish alone"));
 Weather=3;SaveData->TourCastsLeft=7;UpdateFishWater();
 Check(!GiantWeather() && (!IsValid(LakeGiant) || LakeGiant->IsHidden()),TEXT("the nine-cast tour has no event resident"));
 SaveData->TourCastsLeft=-1;UpdateFishWater();
 ALureFish* Unique=LakeGiant;
 Check(IsValid(Unique) && !Unique->IsHidden() && Unique->Weight==15.6f && Unique->LegendId==2 &&
       WaterReport(2).Contains(TEXT("亮片")),TEXT("the point is occupied by a marked pike during night rain"));
 if(!IsValid(Unique))return Errors;
 const int32 Count=Fish.Num();
 UpdateFishWater();TravelTo(0);UpdateFishWater();
 Check(Unique->IsHidden() && !Unique->CanRespondToLure(Unique->Home),TEXT("a neighbouring bank cannot attract the unique pike"));
 TravelTo(2);UpdateFishWater();
 Check(Unique==LakeGiant && Fish.Num()==Count && !Unique->IsHidden() &&
       Unique->CanRespondToLure(Unique->Home) && !Unique->CanRespondToLure(PondLegends::Giant.Landmark),
       TEXT("travel reuses the station and respects deep presentation"));
 ActiveFish=Unique;Phase=EFishingPhase::Fighting;Weather=0;UpdateFishWater();
 Check(!Unique->IsHidden(),TEXT("a change of weather cannot hide a hooked fish"));
 Phase=EFishingPhase::Landed;Feeding=FLureFeeding{};Fight=FFishingFight();Catches=1;
 RecordCatch();
 const int32 Money=SaveData->WorkshopPoints;
 Check(bNewGiant && Money==9 && SaveData->LegendsCaught==4 && !SaveData->Journal.IsEmpty() &&
       SaveData->Journal[0].LegendId==2 && LegendName(2)==TEXT("夜巡者"),TEXT("first landing records the third legend and pays the six-point bonus"));
 TArray<uint8> Bytes;
 const auto* Copy=UGameplayStatics::SaveGameToMemory(SaveData,Bytes)?
  Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
 Check(Copy && Copy->LegendsCaught==4 && Copy->LegendMemory.FindRef(2).Rest>=55.f &&
       Copy->Journal[0].LegendId==2,TEXT("capture and recovery survive serialization without completing woodland goals"));
 RecordCatch();
 Check(!bNewGiant && SaveData->WorkshopPoints==Money+3,TEXT("a repeat landing does not repeat the reward"));
 ResetCast();Weather=3;UpdateFishWater();
 Check(Unique->Cooldown>0 && !Unique->CanRespondToLure(Unique->Home) && WaterReport(2).Contains(TEXT("休息")),
       TEXT("released giant rests through a return trip"));
 UE_LOG(LogTemp,Display,TEXT("LURE_CURRENT_TEST COMPLETE failures=%d"),Errors);
 return Errors;
}

// Isolated free-play capture. Fast-forward only the calendar to the last
// seconds of dusk, then use ordinary alignment, casts, retrieval and controls.
void ALurePawn::RunCurrentCapture(float Dt){
 static float Age=0,Hold=0;
 static bool Launched=false;
 static TSet<FString> Frames;
 Age+=Dt;
 auto Shot=[&](const TCHAR* Name){
  if(Frames.Contains(Name))return;
  if(!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))){
   if(FScreenshotRequest::IsScreenshotRequested())return;
   const FString File=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Current")/(FString(Name)+TEXT(".png")));
   FScreenshotRequest::RequestScreenshot(File,true,false);
  }
  Frames.Add(Name);
  UE_LOG(LogTemp,Display,TEXT("CURRENT_FRAME %s game=%.2f"),Name,Age);
 };
 if(Age>125.f || (Launched && Phase==EFishingPhase::Ready)){
  UE_LOG(LogTemp,Error,TEXT("CURRENT_CAPTURE FAIL phase=%d catches=%d shots=%d"),int32(Phase),Catches,Frames.Num());
  FPlatformMisc::RequestExitWithStatus(false,1);return;
 }
 if(Age<=Dt){
  MenuAction(TEXT("play"));TravelTo(2);Pad.bSimulated=true;PadActive(true);
  SaveData->bNaturalCycle=true;TimeOfDay=2;Weather=1;SaveData->CycleSeconds=171.f;
  ApplyEnvironment();ReleaseMouse();MenuAction(TEXT("settings"));
 }
 if(Age<1.4f){if(Age>.9f)Shot(TEXT("Forecast"));return;}
 if(Phase==EFishingPhase::Ready){
  if(bMenuOpen){MenuAction(TEXT("play"));AlignCast();}
  if(Age>2.8f)Shot(TEXT("Point"));
  if(GiantWeather() && Age>11.6f)Shot(TEXT("Rain"));
  if(Age>13.3f && GiantWeather()){AlignCast();PressCast();}
 }else if(Phase==EFishingPhase::Charging){
  float Low=0,High=0;
  if(AimBand(Low,High)){
   if(Charge>=Low)Shot(TEXT("Cast"));
   if(Charge>=(Low+High)*.5f){ReleaseCast();Launched=true;}
  }
 }else if(Phase==EFishingPhase::Retrieving){
  const float T=PhaseTime-2.27f;
  if(T>=0 && FMath::Fmod(T,2.f)<1.17f)ReelStart();else ReelStop();
 }else if(Phase==EFishingPhase::Bite){
  if(BiteProgress()>=.43f)Strike();
 }else if(Phase==EFishingPhase::Fighting){
  if(Fight.Time>2.f)Shot(TEXT("Fight"));
  if(Fight.Move==EFightMove::Recover)ReelStart();else ReelStop();
  const float Goal=Fight.IsSurging()?.4f:.55f;
  if(Drag>Goal+.02f)DragDown();else if(Drag<Goal-.02f)DragUp();
  const float Pitch=Fight.Move==EFightMove::Dive?22.f:Fight.Move==EFightMove::Jump?-22.f:0.f;
  const float Side=Fight.Move==EFightMove::HeadShake?1.f:Fight.RequiredSide();
  // With pad prompts active the combat input comes from the left stick.
  Pad.Move=FVector2D(Side*.9f,Pitch/25.f);
  if(Fight.CanPump() && Reeling && Fight.MoveTime>Fight.PumpOpenTime()+.2f)Strike();
 }else if(Phase==EFishingPhase::Landing && PhaseTime>.43f){Pad.Move=FVector2D::ZeroVector;Strike();}
 else if(Phase==EFishingPhase::Landed){
  Hold+=Dt;
  if(Hold>.95f)Shot(TEXT("Giant"));
  if(Hold>2.f && !bMenuOpen)OpenJournal();
  if(Hold>2.6f)Shot(TEXT("Book"));
  if(Hold>3.6f){
   const int32 Id=SaveData->Journal.IsEmpty()?-1:SaveData->Journal[0].LegendId;
   const bool Ok=bNewGiant && Id==2 && (SaveData->LegendsCaught&4) && Catches==1 && Frames.Num()==7;
   UE_LOG(LogTemp,Display,TEXT("CURRENT_CAPTURE %s catches=%d id=%d bonus=%d frames=%d"),Ok?TEXT("PASS"):TEXT("FAIL"),Catches,Id,bNewGiant?6:0,Frames.Num());
   FPlatformMisc::RequestExitWithStatus(false,Ok?0:1);
  }
 }
}
