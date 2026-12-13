#include "LureWorld.h"
#include "LureSave.h"
#include "CoveTerrain.h"
#include "CoveEnvironment.h"
#include "FishingVisuals.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "LureSaveReader.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

void ALurePawn::RunTrailTest(){
 int32 Errors=0;
 auto Check=[&](bool Pass,const TCHAR* Label){
  UE_LOG(LogTemp,Display,TEXT("LURE_TRAIL %s: %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Label);
  Errors+=!Pass;
 };
 // Catch a stale generated reflection unit after changing a native
 // member embedded before these arrays. Incorrect offsets break GC.
 auto* Fry=GetClass()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(ALurePawn,Baitfish));
 Check(Fry && Fry->GetOffset_ForInternal()==STRUCT_OFFSET(ALurePawn,Baitfish) &&
  GetClass()->GetPropertiesSize()==sizeof(ALurePawn),TEXT("pawn size and last reflected array offset agree with compiled code"));
 Check(Landscape && Landscape->TrailsLoaded(),TEXT("authored landform, forest and extended water are loaded"));
 Check(!TrailAudio.HasMissingSounds(),TEXT("terrain footsteps, ambient loops and action sounds are available"));
 MenuAction(TEXT("play"));
 Check(!Discovered(3) && !Discovered(4) && !Discovered(5) && !Discovered(-1),TEXT("no hidden water is credited before discovery"));
 for(int32 Index:{3,4}){
  TravelTo(0);
  const FVector Origin=GetActorLocation();
  TravelTo(Index);
  Check(Spot==0 && GetActorLocation()==Origin,TEXT("cannot teleport to an undiscovered shore"));
  ToggleMap();FollowTrail(Index);
  Check(Tracking==Index && !bMenuOpen && GetActorLocation()==Origin,TEXT("map selection sets a bearing without moving the player"));
  FrameDelta=1.f/30.f;
  bool Grounded=true,Forest=false;
  int32 Steps=0,SharpTurns=0;
  double LastYaw=GetControlRotation().Yaw;
  while(Tracking && ++Steps<1650){
   AlignCast();
   const double Yaw=GetControlRotation().Yaw;
   if(FMath::Abs(FMath::FindDeltaAngleDegrees(LastYaw,Yaw))>70.)++SharpTurns;
   LastYaw=Yaw;
   MoveForward(1);UpdateDiscovery();
   const FVector P=GetActorLocation();
   Grounded&=P.Z>0 && FMath::Abs(P.Z-Cove::Height(P.X,P.Y))<.1f;
   if(!AtBank() && !Forest){PressCast();Forest=Phase==EFishingPhase::Ready;}
  }
  UE_LOG(LogTemp,Display,TEXT("LURE_TRAIL walk index=%d frames=%d at=%s"),Index,Steps,*GetActorLocation().ToString());
  Check(Steps>350 && Steps<1650 && Grounded && Forest && Spot==Index && Discovered(Index) && !Tracking,
    TEXT("follow posted directions on foot, stay on land and discover the water"));
  if(Index==4)Check(SharpTurns==1,TEXT("blue trail makes one sharp turn at the fork without swinging back"));
  Check(TrailAudio.Steps>0,TEXT("walking actual distance triggers a step"));
  TravelTo(0);FollowTrail(Index);UpdateFishWater();
  float Low=0,High=0;
  Check(Spot==Index && AtBank() && GetActorLocation().Equals(BankLocation(Index)) &&
    AimBand(Low,High) && CanLandAt(PredictCast(.5f*(Low+High)).Landing()) &&
    !CanLandAt(FVector(2000,0,0)),TEXT("quick return has a valid local casting target and rejects cross-basin casts"));
  for(int32 J=0;J<180;++J)MoveForward(1);
  const FVector At=GetActorLocation();
  Check(Cove::Basin(Index).Distance(At.X,At.Y)>100 && At.Z>0,TEXT("forward input is stopped by the real pond shore"));
 }
 for(int32 From:{3,4}){
  const int32 To=7-From;
  TravelTo(From);
  SaveData->DiscoveredPonds&=~(1<<(To-3));
  FollowTrail(To);
  int32 Steps=0;
  while(Tracking && ++Steps<1800){
   AlignCast();MoveForward(1);UpdateDiscovery();
  }
  UE_LOG(LogTemp,Display,TEXT("LURE_TRAIL cross from=%d to=%d steps=%d at=%s goal=%s"),From,To,Steps,*GetActorLocation().ToString(),*TrailWaypoint().ToString());
  Check(Steps>500 && Steps<1800 && !Tracking && Spot==To && Discovered(To),
    TEXT("follow the branching path from the other pond without returning to the lake"));
 }
 TArray<uint8> Bytes;
 const bool Serialized=UGameplayStatics::SaveGameToMemory(SaveData,Bytes);
 auto* ReadBack=Serialized?Cast<ULureSave>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
 Check(ReadBack && ReadBack->DiscoveredPonds==3,TEXT("discovery persists across save serialization"));
 bMenuOpen=true;ToggleTour();
 GoHidden();GoMist();
 Check(OnTour() && Spot==0 && Tracking==0 && SaveData->TourCastsLeft==9,TEXT("two extra ponds cannot bypass or debit the three-spot tour"));
 bMenuOpen=true;ToggleTour();MenuAction(TEXT("play"));
 Errors+=TestLureSaveReader();
 Errors+=RunLegendTest();
 Errors+=RunPondBalanceTest();
 Errors+=RunDayCycleTest();
 Errors+=RunFieldNotesTest();
 Errors+=RunFeedingTest();
 Errors+=RunRiseTest();
 Errors+=RunBitePlanTest();
 Errors+=RunCurrentTest();
 UE_LOG(LogTemp,Display,TEXT("LURE_TRAIL COMPLETE failures=%d"),Errors);
 FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}

// Render real game frames from an isolated session. Walk the common path,
// cast from the discovered bank and wait for an actual pursuit and strike.
void ALurePawn::RunTrailCapture(float Dt){
 static int32 Stage=0;
 static float Age=0,Total=0,WakeAge=0;
 static TSet<FString> Shots;
 auto Next=[&](){++Stage;Age=0;};
 auto Shot=[&](const TCHAR* Name){
  if(Shots.Contains(Name) || FScreenshotRequest::IsScreenshotRequested())return;
  Shots.Add(Name);
  FString Folder;
  if(!FParse::Value(FCommandLine::Get(),TEXT("LureTrailOutput="),Folder))Folder=FPaths::ProjectSavedDir()/TEXT("Trails");
  const FString Path=FPaths::ConvertRelativePathToFull(Folder/FString::Printf(TEXT("%s.png"),Name));
  FScreenshotRequest::RequestScreenshot(Path,true,false);
  UE_LOG(LogTemp,Display,TEXT("TRAIL_CAPTURE frame=%s game=%.2f"),Name,Total);
 };
 Total+=Dt;Age+=Dt;
 if(Total>110){
  UE_LOG(LogTemp,Error,TEXT("TRAIL_CAPTURE timeout stage=%d position=%s"),Stage,*GetActorLocation().ToString());
  FPlatformMisc::RequestExitWithStatus(false,1);return;
 }
 switch(Stage){
 case 0:
  if(Age>.5f){MenuAction(TEXT("play"));ToggleMap();Next();}
  break;
 case 1:
  if(Age>4)Shot(TEXT("Map"));
  if(Age>5){ToggleMap();OpenWorkshop();WorkshopAction(FWorkshopMenu::Right);Next();}
  break;
 case 2:
  if(Age>1)Shot(TEXT("Workshop"));
  if(Age>2 && MenuPage==6){OpenWorkshop();OpenFieldNotes();}
  if(Age>3)Shot(TEXT("Notes"));
  if(Age>4){OpenFieldNotes();GoHidden();TogglePerspective();Next();}
  break;
 case 3:
  if(Tracking){
   AlignCast();MoveForward(1);
   if(GetActorLocation().X<-1880)Shot(TEXT("Path"));
  }else if(Spot==3)Next();
  break;
 case 4:
  if(Age>.55f)Shot(TEXT("Arrival"));
  if(Age>2){GoHidden();TogglePerspective();bCleanView=true;TimeOfDay=2;ApplyEnvironment();Next();}
  break;
 case 5:
  if(Age>3)Shot(TEXT("Hidden"));
  if(Age>4){AlignCast();PressCast();Next();}
  break;
 case 6:{
  float Low=0,High=0;
  if(AimBand(Low,High) && Charge>=.5f*(Low+High)){ReleaseCast();Next();}
  break;
 }
 case 7:
  if(Phase==EFishingPhase::Retrieving){
   if(TwitchAge()>.95f)Strike();
   for(auto* F:Fish)if(IsValid(F) && F->WakeVisible() && F->InterestLevel>.24f){
    WakeAge+=Dt;
    if(WakeAge>.25f)Shot(TEXT("Follow"));
    break;
   }
  }else if(Phase==EFishingPhase::Bite){
   if(PhaseTime>.21f){Shot(TEXT("Strike"));Next();}
  }
  break;
 case 8:
  if(Age>.55f){
   ResetCast();GoBay();GoMist();TimeOfDay=0;Weather=2;ApplyEnvironment();Next();
  }
  break;
 case 9:
  if(Tracking){AlignCast();MoveForward(1);}
  else if(Spot==4){GoMist();Next();}
  break;
 case 10:
  if(Age>3)Shot(TEXT("Mist"));
  if(Age>4){
   UE_LOG(LogTemp,Display,TEXT("TRAIL_CAPTURE COMPLETE count=%d"),Shots.Num());
   FPlatformMisc::RequestExitWithStatus(false,Shots.Num()==9?0:1);
  }
  break;
 }
}
